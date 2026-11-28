#include "base/package_api.h"

#include "gateway.h"

#include "backend.h"
#include "base/internal/external_port.h"
#include "base/internal/port.h"
#include "comm.h"
#include "packages/core/dns.h"
#include "user.h"
#include "vm/context.h"
#include "vm/internal/simulate.h"
#include "vm/owner.h"

#include <event2/event.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <charconv>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "gateway_session_internal.h"

bool gateway_json_object_members(std::string_view encoded, std::string_view* members) {
  if (!members || encoded.size() < 2 || encoded.front() != '{' || encoded.back() != '}') {
    return false;
  }
  *members = encoded.substr(1, encoded.size() - 2);
  return true;
}

bool gateway_parse_json_object(std::string_view encoded, nlohmann::json* object) {
  if (encoded.empty()) {
    return false;
  }
  auto parsed = nlohmann::json::parse(encoded.begin(), encoded.end(), nullptr, false);
  if (parsed.is_discarded() || !parsed.is_object()) {
    return false;
  }
  if (object) {
    *object = std::move(parsed);
  }
  return true;
}

bool gateway_validate_chat_stable_child_json(std::string_view encoded) {
  nlohmann::json payload;
  return gateway_parse_json_object(encoded, &payload) && !payload.contains("meta");
}

bool gateway_validate_chat_outer_dynamic_json(std::string_view encoded, std::string_view* members) {
  nlohmann::json payload;
  return gateway_parse_json_object(encoded, &payload) && payload.size() == 1 &&
         payload.contains("meta") && payload["meta"].is_object() &&
         gateway_json_object_members(encoded, members);
}

bool gateway_append_lpc_int(LPC_INT value, std::string* out) {
  char buffer[std::numeric_limits<LPC_INT>::digits10 + 4];
  auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
  if (!out || result.ec != std::errc{}) {
    return false;
  }
  out->append(buffer, static_cast<size_t>(result.ptr - buffer));
  return true;
}

bool gateway_build_preencoded_chat_batch_frame(
    const std::vector<std::string_view>& stable_children_json, LPC_INT message_epoch,
    LPC_INT first_server_seq, LPC_INT sent_at, std::string_view outer_dynamic_json,
    std::string* frame) {
  constexpr std::string_view kFramePrefix = "\x1bXKBACH{\"messages\":[";
  constexpr std::string_view kChildPrefix = "{\"type\":\"CHAT\",\"payload\":{";
  constexpr std::string_view kChildMetaPrefix = "\"meta\":{\"stream\":\"message\",\"server_seq\":";
  constexpr std::string_view kSentAtPrefix = ",\"sent_at\":";
  constexpr std::string_view kEpochPrefix = ",\"priority\":\"normal\",\"epoch\":";
  constexpr std::string_view kChildSuffix = ",\"reliability\":\"important\"}}}";
  std::string_view outer_members;
  std::vector<std::string_view> stable_members_json;
  const auto child_overhead = kChildPrefix.size() + kChildMetaPrefix.size() + kSentAtPrefix.size() +
                              kEpochPrefix.size() + kChildSuffix.size() + 72;
  const auto maximum_size = frame ? frame->max_size() : 0;
  size_t estimated_size;

  if (!frame || stable_children_json.empty() || message_epoch < 0 || first_server_seq <= 0 ||
      sent_at <= 0 ||
      !gateway_validate_chat_outer_dynamic_json(outer_dynamic_json, &outer_members) ||
      stable_children_json.size() > static_cast<size_t>(std::numeric_limits<LPC_INT>::max()) ||
      first_server_seq > std::numeric_limits<LPC_INT>::max() -
                             static_cast<LPC_INT>(stable_children_json.size() - 1)) {
    return false;
  }

  stable_members_json.reserve(stable_children_json.size());
  if (outer_members.size() > maximum_size - kFramePrefix.size() - 4) {
    return false;
  }
  estimated_size = kFramePrefix.size() + outer_members.size() + 4;
  for (const auto stable_json : stable_children_json) {
    std::string_view stable_members;
    if (!gateway_validate_chat_stable_child_json(stable_json) ||
        !gateway_json_object_members(stable_json, &stable_members) ||
        stable_json.size() > maximum_size - estimated_size ||
        child_overhead > maximum_size - estimated_size - stable_json.size()) {
      return false;
    }
    stable_members_json.push_back(stable_members);
    estimated_size += stable_json.size() + child_overhead;
  }

  frame->clear();
  frame->reserve(estimated_size);
  frame->append(kFramePrefix);
  for (size_t index = 0; index < stable_children_json.size(); ++index) {
    const auto stable_members = stable_members_json[index];
    if (index > 0) {
      frame->push_back(',');
    }
    frame->append(kChildPrefix);
    if (!stable_members.empty()) {
      frame->append(stable_members);
      frame->push_back(',');
    }
    frame->append(kChildMetaPrefix);
    if (!gateway_append_lpc_int(first_server_seq + static_cast<LPC_INT>(index), frame)) {
      frame->clear();
      return false;
    }
    frame->append(kSentAtPrefix);
    if (!gateway_append_lpc_int(sent_at, frame)) {
      frame->clear();
      return false;
    }
    frame->append(kEpochPrefix);
    if (!gateway_append_lpc_int(message_epoch, frame)) {
      frame->clear();
      return false;
    }
    frame->append(kChildSuffix);
  }
  frame->push_back(']');
  if (!outer_members.empty()) {
    frame->push_back(',');
    frame->append(outer_members);
  }
  frame->append("}\x1b\n");
  return true;
}

bool gateway_parse_and_validate_stable_message_event(
    std::string_view encoded, GatewayMessageEventTemplate* message_template) {
  static const std::unordered_set<std::string> kAllowedKeys{
      "id",      "schema_version", "scope",    "causation_id", "correlation_id",
      "channel", "intent",         "priority", "reliability",  "display_mode",
      "ttl_ms",  "collapse_key",   "text",     "payload",
  };

  if (!message_template || encoded.empty()) {
    return false;
  }
  auto event = nlohmann::json::parse(encoded.begin(), encoded.end(), nullptr, false);
  if (event.is_discarded() || !event.is_object()) {
    return false;
  }
  for (const auto& [key, value] : event.items()) {
    (void)value;
    if (kAllowedKeys.find(key) == kAllowedKeys.end()) {
      return false;
    }
  }
  if (event.size() < 10 || !event.contains("schema_version") ||
      !event["schema_version"].is_number_integer() || event["schema_version"].get<LPC_INT>() != 1 ||
      !event.contains("channel") || !event["channel"].is_string() ||
      event["channel"].get_ref<const std::string&>().empty() || !event.contains("intent") ||
      !event["intent"].is_string() || event["intent"].get_ref<const std::string&>().empty() ||
      !event.contains("priority") || !event["priority"].is_string() ||
      event["priority"].get_ref<const std::string&>().empty() || !event.contains("reliability") ||
      !event["reliability"].is_string() ||
      event["reliability"].get_ref<const std::string&>().empty() ||
      !event.contains("display_mode") || !event["display_mode"].is_string() ||
      event["display_mode"].get_ref<const std::string&>().empty() || !event.contains("ttl_ms") ||
      !event["ttl_ms"].is_number_integer() || event["ttl_ms"].get<LPC_INT>() <= 0 ||
      !event.contains("collapse_key") || !event["collapse_key"].is_string() ||
      !event.contains("text") || !event["text"].is_string() ||
      event["text"].get_ref<const std::string&>().empty() || !event.contains("payload") ||
      !event["payload"].is_object()) {
    return false;
  }
  for (const auto* key : {"id", "causation_id", "correlation_id"}) {
    if (event.contains(key) &&
        (!event[key].is_string() || event[key].get_ref<const std::string&>().empty())) {
      return false;
    }
  }
  if (event.contains("scope") && !event["scope"].is_object()) {
    return false;
  }

  auto canonical = event.dump();
  if (canonical.size() < 2 || canonical.front() != '{' || canonical.back() != '}') {
    return false;
  }
  GatewayMessageEventTemplate parsed;
  parsed.encoded.assign(encoded.data(), encoded.size());
  parsed.stable_members.assign(canonical.data() + 1, canonical.size() - 2);
  parsed.reliability_json = event["reliability"].dump();
  parsed.priority_json = event["priority"].dump();
  if (!event["collapse_key"].get_ref<const std::string&>().empty()) {
    parsed.collapse_key_json = event["collapse_key"].dump();
  }
  if (!gateway_escape_json_string_content(parsed.stable_members,
                                          &parsed.outer_escaped_stable_members) ||
      !gateway_escape_json_string_content(parsed.reliability_json,
                                          &parsed.outer_escaped_reliability_json) ||
      !gateway_escape_json_string_content(parsed.priority_json,
                                          &parsed.outer_escaped_priority_json) ||
      (!parsed.collapse_key_json.empty() &&
       !gateway_escape_json_string_content(parsed.collapse_key_json,
                                           &parsed.outer_escaped_collapse_key_json))) {
    return false;
  }
  parsed.ttl_ms = event["ttl_ms"].get<LPC_INT>();
  parsed.has_id = event.contains("id");
  parsed.has_scope = event.contains("scope");
  parsed.has_causation_id = event.contains("causation_id");
  parsed.has_correlation_id = event.contains("correlation_id");
  *message_template = std::move(parsed);
  return true;
}

size_t gateway_message_event_template_bytes(const GatewayMessageEventTemplate& message_template) {
  return sizeof(message_template) + message_template.encoded.size() +
         message_template.stable_members.size() + message_template.reliability_json.size() +
         message_template.priority_json.size() + message_template.collapse_key_json.size() +
         message_template.outer_escaped_stable_members.size() +
         message_template.outer_escaped_reliability_json.size() +
         message_template.outer_escaped_priority_json.size() +
         message_template.outer_escaped_collapse_key_json.size();
}

const GatewayMessageEventTemplate* gateway_resolve_message_event_template(
    std::string_view encoded, GatewayMessageEventTemplate* uncached) {
  if (!uncached || encoded.empty()) {
    return nullptr;
  }
  if (encoded.size() > kGatewayMessageEventTemplateCacheMaxItemBytes) {
    g_gateway_runtime_counters.message_event_template_cache_bypasses.fetch_add(
        1, std::memory_order_relaxed);
    return gateway_parse_and_validate_stable_message_event(encoded, uncached) ? uncached : nullptr;
  }

  const auto cache_key = std::hash<std::string_view>{}(encoded);
  const auto cached = g_gateway_message_event_template_cache.equal_range(cache_key);
  for (auto it = cached.first; it != cached.second; ++it) {
    if (it->second.encoded.size() == encoded.size() &&
        std::equal(encoded.begin(), encoded.end(), it->second.encoded.begin())) {
      g_gateway_runtime_counters.message_event_template_cache_hits.fetch_add(
          1, std::memory_order_relaxed);
      return &it->second;
    }
  }

  g_gateway_runtime_counters.message_event_template_cache_misses.fetch_add(
      1, std::memory_order_relaxed);
  if (!gateway_parse_and_validate_stable_message_event(encoded, uncached)) {
    return nullptr;
  }

  const auto entry_bytes = gateway_message_event_template_bytes(*uncached);
  if (g_gateway_message_event_template_cache.size() >=
          kGatewayMessageEventTemplateCacheMaxEntries ||
      entry_bytes > kGatewayMessageEventTemplateCacheMaxBytes -
                        std::min(g_gateway_message_event_template_cache_bytes,
                                 kGatewayMessageEventTemplateCacheMaxBytes)) {
    g_gateway_runtime_counters.message_event_template_cache_evictions.fetch_add(
        g_gateway_message_event_template_cache.size(), std::memory_order_relaxed);
    g_gateway_message_event_template_cache.clear();
    g_gateway_message_event_template_cache_bytes = 0;
  }
  auto inserted = g_gateway_message_event_template_cache.emplace(cache_key, std::move(*uncached));
  g_gateway_message_event_template_cache_bytes += entry_bytes;
  return &inserted->second;
}

bool gateway_append_message_event_template(const GatewayMessageEventTemplate& message_template,
                                           std::string_view scope_type, std::string_view scope_id,
                                           LPC_INT message_seq, LPC_INT server_seq, LPC_INT epoch,
                                           LPC_INT sent_at, std::string* frame) {
  if (!frame || scope_type.empty() || scope_id.empty() || message_seq <= 0 || server_seq <= 0 ||
      epoch < 0 || sent_at <= 0) {
    return false;
  }

  frame->push_back('{');
  frame->append(message_template.stable_members);
  if (!message_template.has_id) {
    frame->append(",\"id\":\"msg_");
    if (!gateway_append_lpc_int(sent_at, frame)) {
      return false;
    }
    frame->push_back('_');
    if (!gateway_append_lpc_int(message_seq, frame)) {
      return false;
    }
    frame->push_back('"');
  }
  frame->append(",\"seq\":");
  if (!gateway_append_lpc_int(message_seq, frame)) {
    return false;
  }
  if (!message_template.has_scope) {
    frame->append(",\"scope\":{\"type\":");
    if (!gateway_append_json_string(scope_type.data(), scope_type.size(), frame)) {
      return false;
    }
    frame->append(",\"id\":");
    if (!gateway_append_json_string(scope_id.data(), scope_id.size(), frame)) {
      return false;
    }
    frame->push_back('}');
  }
  if (!message_template.has_causation_id) {
    frame->append(",\"causation_id\":\"cmd_");
    if (!gateway_append_lpc_int(message_seq, frame)) {
      return false;
    }
    frame->push_back('"');
  }
  if (!message_template.has_correlation_id) {
    frame->append(",\"correlation_id\":\"txn_");
    if (!gateway_append_lpc_int(message_seq, frame)) {
      return false;
    }
    frame->push_back('"');
  }
  frame->append(",\"timestamp\":");
  if (!gateway_append_lpc_int(sent_at, frame)) {
    return false;
  }
  frame->append(",\"meta\":{\"server_seq\":");
  if (!gateway_append_lpc_int(server_seq, frame)) {
    return false;
  }
  frame->append(",\"stream\":\"message\",\"epoch\":");
  if (!gateway_append_lpc_int(epoch, frame)) {
    return false;
  }
  frame->append(",\"reliability\":");
  frame->append(message_template.reliability_json);
  frame->append(",\"priority\":");
  frame->append(message_template.priority_json);
  frame->append(",\"sent_at\":");
  if (!gateway_append_lpc_int(sent_at, frame)) {
    return false;
  }
  if (!message_template.collapse_key_json.empty()) {
    frame->append(",\"collapse_key\":");
    frame->append(message_template.collapse_key_json);
  }
  frame->append(",\"ttl_ms\":");
  if (!gateway_append_lpc_int(message_template.ttl_ms, frame)) {
    return false;
  }
  frame->append("}}");
  return true;
}

bool gateway_build_preencoded_message_event_batch_frame_impl(
    const std::vector<std::string_view>& stable_children_json,
    const std::vector<const GatewayMessageEventTemplate*>* validated_templates,
    const std::vector<std::string_view>& scope_types, std::string_view scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at, std::string* frame) {
  const auto count =
      validated_templates ? validated_templates->size() : stable_children_json.size();

  if (!frame || count == 0 || scope_types.size() != count || scope_id.empty() ||
      (validated_templates && stable_children_json.size() != 0) || message_seqs.size() != count ||
      server_seqs.size() != count || message_epochs.size() != count || sent_ats.size() != count ||
      slot_server_seq <= 0 || slot_epoch < 0 || slot_sent_at <= 0) {
    return false;
  }

  try {
    frame->clear();
    frame->reserve(64 + count * 384);
    if (count == 1) {
      frame->append("\x1bXKMSGE");
    } else {
      frame->append("\x1bXKBACH{\"messages\":[");
    }

    for (size_t index = 0; index < count; ++index) {
      GatewayMessageEventTemplate uncached;
      const auto message_seq = message_seqs[index];
      const auto server_seq = server_seqs[index];
      const auto epoch = message_epochs[index];
      const auto sent_at = sent_ats[index];

      if (scope_types[index].empty() || message_seq <= 0 || server_seq <= 0 || epoch < 0 ||
          sent_at <= 0) {
        return false;
      }
      const auto* message_template =
          validated_templates
              ? (*validated_templates)[index]
              : gateway_resolve_message_event_template(stable_children_json[index], &uncached);
      if (!message_template) {
        frame->clear();
        return false;
      }
      if (count > 1) {
        if (index > 0) {
          frame->push_back(',');
        }
        frame->append("{\"type\":\"MSGE\",\"payload\":");
      }
      if (!gateway_append_message_event_template(
              *message_template, scope_types[index], scope_id, message_seq,
              count == 1 ? slot_server_seq : server_seq, epoch, sent_at, frame)) {
        frame->clear();
        return false;
      }
      if (count > 1) {
        frame->push_back('}');
      }
    }

    if (count > 1) {
      frame->append("],\"meta\":{\"server_seq\":");
      if (!gateway_append_lpc_int(slot_server_seq, frame)) {
        frame->clear();
        return false;
      }
      frame->append(",\"stream\":\"system\",\"epoch\":");
      if (!gateway_append_lpc_int(slot_epoch, frame)) {
        frame->clear();
        return false;
      }
      frame->append(
          ",\"reliability\":\"important\",\"priority\":\"normal\","
          "\"sent_at\":");
      if (!gateway_append_lpc_int(slot_sent_at, frame)) {
        frame->clear();
        return false;
      }
      frame->append("}}");
    }
    frame->append("\x1b\n");
    return true;
  } catch (const std::exception&) {
    frame->clear();
    return false;
  }
}

bool gateway_build_preencoded_message_event_batch_frame(
    const std::vector<std::string_view>& stable_children_json,
    const std::vector<std::string_view>& scope_types, std::string_view scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at, std::string* frame) {
  return gateway_build_preencoded_message_event_batch_frame_impl(
      stable_children_json, nullptr, scope_types, scope_id, message_seqs, server_seqs,
      message_epochs, sent_ats, slot_server_seq, slot_epoch, slot_sent_at, frame);
}

bool gateway_pending_message_event_projection_matches(const GatewaySession* sess,
                                                      uint64_t reservation_id, uint64_t generation,
                                                      bool require_sealed) {
  const auto* entry = gateway_find_pending_output_entry(sess, reservation_id);
  const auto* batch =
      entry && entry->pending_message_batch ? entry->pending_message_batch.get() : nullptr;
  return generation > 0 && batch && !batch->events.empty() &&
         batch->projection_generation == generation &&
         (!require_sealed || batch->projection_sealed);
}

bool gateway_seal_pending_message_event_projections(const std::vector<GatewaySession*>& sessions,
                                                    const std::vector<uint64_t>& reservation_ids,
                                                    const std::vector<uint64_t>& generations) {
  const auto count = sessions.size();
  std::vector<GatewayPendingMessageEventBatch*> batches;
  if (count == 0 || reservation_ids.size() != count || generations.size() != count) {
    return false;
  }
  batches.reserve(count);
  for (size_t index = 0; index < count; ++index) {
    auto* entry = gateway_find_pending_output_entry(sessions[index], reservation_ids[index]);
    auto* batch =
        entry && entry->pending_message_batch ? entry->pending_message_batch.get() : nullptr;
    if (!batch || batch->events.empty() || batch->projection_sealed || generations[index] == 0 ||
        batch->projection_generation != generations[index]) {
      return false;
    }
    batches.push_back(batch);
  }
  for (auto* batch : batches) {
    batch->projection_sealed = true;
  }
  return true;
}

uint64_t gateway_next_message_event_wave_id() {
  const auto wave_id = g_gateway_next_message_event_wave_id.fetch_add(1, std::memory_order_relaxed);
  if (wave_id == 0 || wave_id > static_cast<uint64_t>(std::numeric_limits<LPC_INT>::max())) {
    return 0;
  }
  return wave_id;
}

bool gateway_append_validated_message_event_wave(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<LPC_INT>& slot_server_seqs, const std::vector<LPC_INT>& message_server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& scope_type, LPC_INT sent_at, size_t batch_limit,
    const GatewayMessageEventTemplate& message_template, uint64_t wave_id,
    const std::vector<bool>* reservation_reused, size_t text_length = 0,
    uint64_t appended_at_ns = 0) {
  const auto count = sessions.size();
  std::unordered_set<GatewaySession*> unique_sessions;
  std::vector<GatewayOutputEntry*> entries;
  std::vector<std::unique_ptr<GatewayPendingMessageEventBatch>> new_batches;
  std::vector<uint64_t> next_generations;

  if (count == 0 || reservation_ids.size() != count || slot_server_seqs.size() != count ||
      message_server_seqs.size() != count || message_epochs.size() != count ||
      message_seqs.size() != count || scope_type.empty() || sent_at <= 0 || batch_limit == 0 ||
      wave_id == 0 || (reservation_reused && reservation_reused->size() != count)) {
    return false;
  }

  entries.reserve(count);
  next_generations.reserve(count);
  unique_sessions.reserve(count);
  for (size_t index = 0; index < count; ++index) {
    auto* sess = sessions[index];
    if (!sess || !unique_sessions.insert(sess).second || reservation_ids[index] == 0 ||
        slot_server_seqs[index] <= 0 || message_server_seqs[index] <= 0 ||
        message_epochs[index] < 0 || message_seqs[index] <= 0) {
      return false;
    }
    auto* entry = gateway_find_pending_output_entry(sess, reservation_ids[index]);
    const auto pending_count =
        entry && entry->pending_message_batch ? entry->pending_message_batch->events.size() : 0;
    if (!entry || pending_count >= batch_limit ||
        (entry->pending_message_batch && entry->pending_message_batch->projection_sealed)) {
      return false;
    }
    if (entry->pending_message_batch &&
        (entry->pending_message_batch->slot_server_seq <= 0 ||
         entry->pending_message_batch->slot_sent_at <= 0 ||
         entry->pending_message_batch->projection_generation ==
             std::numeric_limits<uint64_t>::max() ||
         text_length > std::numeric_limits<size_t>::max() -
                           entry->pending_message_batch->text_length_total)) {
      return false;
    }
    entries.push_back(entry);
    next_generations.push_back(
        entry->pending_message_batch ? entry->pending_message_batch->projection_generation + 1 : 1);
  }

  std::shared_ptr<const GatewayPreencodedMessageEventWave> wave;
  try {
    new_batches.resize(count);
    auto mutable_wave = std::make_shared<GatewayPreencodedMessageEventWave>();
    mutable_wave->scope_type = scope_type;
    if (!gateway_encode_inner_json_string_for_outer(scope_type,
                                                    &mutable_wave->outer_escaped_scope_type_json)) {
      return false;
    }
    auto& stored_template = mutable_wave->message_template;
    stored_template.stable_members = message_template.stable_members;
    stored_template.reliability_json = message_template.reliability_json;
    stored_template.priority_json = message_template.priority_json;
    stored_template.collapse_key_json = message_template.collapse_key_json;
    stored_template.outer_escaped_stable_members = message_template.outer_escaped_stable_members;
    stored_template.outer_escaped_reliability_json =
        message_template.outer_escaped_reliability_json;
    stored_template.outer_escaped_priority_json = message_template.outer_escaped_priority_json;
    stored_template.outer_escaped_collapse_key_json =
        message_template.outer_escaped_collapse_key_json;
    stored_template.ttl_ms = message_template.ttl_ms;
    stored_template.has_id = message_template.has_id;
    stored_template.has_scope = message_template.has_scope;
    stored_template.has_causation_id = message_template.has_causation_id;
    stored_template.has_correlation_id = message_template.has_correlation_id;
    mutable_wave->wave_id = wave_id;
    mutable_wave->sent_at = sent_at;
    wave = std::move(mutable_wave);
    for (size_t index = 0; index < count; ++index) {
      auto* entry = entries[index];
      if (!entry->pending_message_batch) {
        new_batches[index] = std::make_unique<GatewayPendingMessageEventBatch>();
        new_batches[index]->events.reserve(1);
      } else {
        entry->pending_message_batch->events.reserve(entry->pending_message_batch->events.size() +
                                                     1);
      }
    }
  } catch (const std::bad_alloc&) {
    return false;
  }

  for (size_t index = 0; index < count; ++index) {
    auto* entry = entries[index];
    if (!entry->pending_message_batch) {
      entry->pending_message_batch = std::move(new_batches[index]);
      entry->pending_message_batch->slot_server_seq = slot_server_seqs[index];
      entry->pending_message_batch->slot_sent_at = sent_at;
      entry->pending_message_batch->created_at_ns = appended_at_ns;
    }
    const auto reservation_origin =
        !reservation_reused            ? GatewayMessageEventReservationOrigin::kUnspecified
        : (*reservation_reused)[index] ? GatewayMessageEventReservationOrigin::kReused
                                       : GatewayMessageEventReservationOrigin::kCreated;
    entry->pending_message_batch->events.push_back(
        {wave, message_seqs[index], message_server_seqs[index], message_epochs[index], text_length,
         appended_at_ns, reservation_origin});
    entry->pending_message_batch->text_length_total += text_length;
    if (appended_at_ns > 0) {
      entry->pending_message_batch->last_append_at_ns = appended_at_ns;
    }
    entry->pending_message_batch->projection_generation = next_generations[index];
  }
  return true;
}

bool gateway_append_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<LPC_INT>& slot_server_seqs, const std::vector<LPC_INT>& message_server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit) {
  GatewayMessageEventTemplate uncached;
  const auto* message_template = gateway_resolve_message_event_template(stable_json, &uncached);
  const auto wave_id = gateway_next_message_event_wave_id();
  return message_template && wave_id > 0 &&
         gateway_append_validated_message_event_wave(
             sessions, reservation_ids, slot_server_seqs, message_server_seqs, message_epochs,
             message_seqs, scope_type, sent_at, batch_limit, *message_template, wave_id, nullptr);
}

bool gateway_reserve_and_append_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions,
    const std::vector<uint64_t>& existing_reservation_ids, LPC_INT first_server_seq,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit, GatewaySessionBatchReservationResult* result) {
  if (!result) {
    return false;
  }
  result->reservation_ids.clear();
  result->reused.clear();
  result->wave_id = 0;

  const auto count = sessions.size();
  const auto max_seq = std::numeric_limits<LPC_INT>::max();
  if (first_server_seq <= 0 || count == 0 ||
      count > static_cast<size_t>((max_seq - first_server_seq + 1) / 2)) {
    return false;
  }

  std::vector<LPC_INT> slot_server_seqs;
  std::vector<LPC_INT> message_server_seqs;
  try {
    slot_server_seqs.reserve(count);
    message_server_seqs.reserve(count);
    for (size_t index = 0; index < count; ++index) {
      const auto slot_server_seq = first_server_seq + static_cast<LPC_INT>(index * 2);
      slot_server_seqs.push_back(slot_server_seq);
      message_server_seqs.push_back(slot_server_seq + 1);
    }
  } catch (const std::bad_alloc&) {
    return false;
  }

  GatewayMessageEventTemplate uncached;
  const auto* message_template = gateway_resolve_message_event_template(stable_json, &uncached);
  if (!message_template ||
      !gateway_reserve_session_outputs(sessions, existing_reservation_ids, result)) {
    return false;
  }

  result->wave_id = gateway_next_message_event_wave_id();
  if (result->wave_id > 0 &&
      gateway_append_validated_message_event_wave(
          sessions, result->reservation_ids, slot_server_seqs, message_server_seqs, message_epochs,
          message_seqs, scope_type, sent_at, batch_limit, *message_template, result->wave_id,
          &result->reused)) {
    return true;
  }

  for (size_t index = 0; index < sessions.size(); ++index) {
    if (!result->reused[index]) {
      gateway_release_session_output_with_writer(sessions[index], result->reservation_ids[index],
                                                 [](int, const char*, size_t) -> int {
                                                   return 0;
                                                 });
    }
  }
  result->reservation_ids.clear();
  result->reused.clear();
  result->wave_id = 0;
  return false;
}

bool gateway_reserve_and_append_compact_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, LPC_INT first_server_seq,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit, size_t text_length, GatewaySessionCompactMessageEventWaveResult* result) {
  std::unordered_set<GatewaySession*> unique_sessions;
  std::vector<uint64_t> reservation_ids;
  std::vector<bool> reused;
  std::vector<std::pair<GatewaySession*, uint64_t>> created;
  std::vector<LPC_INT> slot_server_seqs;
  std::vector<LPC_INT> message_server_seqs;
  GatewayMessageEventTemplate uncached;
  const auto count = sessions.size();
  const auto max_seq = std::numeric_limits<LPC_INT>::max();

  if (!result) {
    return false;
  }
  *result = GatewaySessionCompactMessageEventWaveResult{};
  if (count == 0 || message_epochs.size() != count || message_seqs.size() != count ||
      stable_json.empty() || scope_type.empty() || sent_at <= 0 || batch_limit == 0 ||
      text_length == 0 || first_server_seq <= 0 ||
      count > static_cast<size_t>((max_seq - first_server_seq + 1) / 2)) {
    return false;
  }
  const auto* message_template = gateway_resolve_message_event_template(stable_json, &uncached);
  if (!message_template) {
    return false;
  }

  try {
    unique_sessions.reserve(count);
    reservation_ids.reserve(count);
    reused.reserve(count);
    created.reserve(count);
    slot_server_seqs.reserve(count);
    message_server_seqs.reserve(count);
    result->created_indices.reserve(count);
    result->created_reservation_ids.reserve(count);
    result->created_slot_server_seqs.reserve(count);
    result->full_indices.reserve(count);
    for (size_t index = 0; index < count; ++index) {
      auto* sess = sessions[index];
      if (!sess || !unique_sessions.insert(sess).second || message_epochs[index] < 0 ||
          message_seqs[index] <= 0) {
        return false;
      }
      const auto slot_server_seq = first_server_seq + static_cast<LPC_INT>(index * 2);
      slot_server_seqs.push_back(slot_server_seq);
      message_server_seqs.push_back(slot_server_seq + 1);

      auto* tail = sess->output_fifo.empty() ? nullptr : &sess->output_fifo.back();
      auto* batch = tail && !tail->ready && tail->pending_message_batch
                        ? tail->pending_message_batch.get()
                        : nullptr;
      if (batch && !batch->registered) {
        return false;
      }
      const bool can_reuse =
          batch && !batch->projection_sealed && batch->events.size() < batch_limit;
      if (!can_reuse && sess->output_fifo.size() >= sess->output_fifo_max_depth) {
        return false;
      }
      if (can_reuse) {
        reservation_ids.push_back(tail->reservation_id);
        reused.push_back(true);
      } else {
        reservation_ids.push_back(0);
        reused.push_back(false);
      }
    }

    for (size_t index = 0; index < count; ++index) {
      if (reused[index]) {
        continue;
      }
      const auto reservation_id = gateway_reserve_session_output(sessions[index]);
      if (reservation_id == 0) {
        for (auto it = created.rbegin(); it != created.rend(); ++it) {
          gateway_release_session_output_with_writer(it->first, it->second,
                                                     [](int, const char*, size_t) -> int {
                                                       return 0;
                                                     });
        }
        return false;
      }
      reservation_ids[index] = reservation_id;
      created.emplace_back(sessions[index], reservation_id);
    }
  } catch (const std::bad_alloc&) {
    for (auto it = created.rbegin(); it != created.rend(); ++it) {
      gateway_release_session_output_with_writer(it->first, it->second,
                                                 [](int, const char*, size_t) -> int {
                                                   return 0;
                                                 });
    }
    return false;
  }

  const auto wave_id = gateway_next_message_event_wave_id();
  const auto appended_at_ns = gateway_session_now_ns();
  if (wave_id == 0 || appended_at_ns == 0 ||
      !gateway_append_validated_message_event_wave(
          sessions, reservation_ids, slot_server_seqs, message_server_seqs, message_epochs,
          message_seqs, scope_type, sent_at, batch_limit, *message_template, wave_id, &reused,
          text_length, appended_at_ns)) {
    for (auto it = created.rbegin(); it != created.rend(); ++it) {
      gateway_release_session_output_with_writer(it->first, it->second,
                                                 [](int, const char*, size_t) -> int {
                                                   return 0;
                                                 });
    }
    return false;
  }

  try {
    result->wave_id = wave_id;
    for (size_t index = 0; index < count; ++index) {
      const auto* batch = sessions[index]->output_fifo.back().pending_message_batch.get();
      if (reused[index]) {
        result->reused_count++;
      } else {
        result->created_indices.push_back(index);
        result->created_reservation_ids.push_back(reservation_ids[index]);
        result->created_slot_server_seqs.push_back(slot_server_seqs[index]);
      }
      if (batch && batch->events.size() >= batch_limit) {
        result->full_indices.push_back(index);
      }
    }
  } catch (const std::bad_alloc&) {
    gateway_rollback_compact_preencoded_message_event_wave_with_writer(
        sessions, wave_id, [](int, const char*, size_t) -> int {
          return 0;
        });
    *result = GatewaySessionCompactMessageEventWaveResult{};
    return false;
  }
  return true;
}

bool gateway_commit_compact_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, uint64_t wave_id) {
  std::vector<GatewayPendingMessageEventBatch*> created_batches;
  std::unordered_set<GatewaySession*> unique_sessions;
  if (sessions.empty() || wave_id == 0) {
    return false;
  }
  try {
    created_batches.reserve(sessions.size());
    unique_sessions.reserve(sessions.size());
    for (auto* sess : sessions) {
      if (!sess || !unique_sessions.insert(sess).second || sess->output_fifo.empty()) {
        return false;
      }
      auto& entry = sess->output_fifo.back();
      auto* batch =
          !entry.ready && entry.pending_message_batch ? entry.pending_message_batch.get() : nullptr;
      if (!batch || batch->events.empty() || !batch->events.back().wave ||
          batch->events.back().wave->wave_id != wave_id) {
        return false;
      }
      const auto origin = batch->events.back().reservation_origin;
      if (origin == GatewayMessageEventReservationOrigin::kCreated) {
        if (batch->registered) {
          return false;
        }
        created_batches.push_back(batch);
      } else if (origin != GatewayMessageEventReservationOrigin::kReused || !batch->registered) {
        return false;
      }
    }
  } catch (const std::bad_alloc&) {
    return false;
  }
  for (auto* batch : created_batches) {
    batch->registered = true;
  }
  return true;
}

bool gateway_rollback_compact_preencoded_message_event_wave_with_writer(
    const std::vector<GatewaySession*>& sessions, uint64_t wave_id, GatewayOutputWriter writer) {
  std::vector<GatewayOutputEntry*> entries;
  std::vector<bool> reused;
  std::unordered_set<GatewaySession*> unique_sessions;
  if (sessions.empty() || wave_id == 0 || !writer) {
    return false;
  }
  try {
    entries.reserve(sessions.size());
    reused.reserve(sessions.size());
    unique_sessions.reserve(sessions.size());
    for (auto* sess : sessions) {
      if (!sess || !unique_sessions.insert(sess).second || sess->output_fifo.empty()) {
        return false;
      }
      auto* entry = &sess->output_fifo.back();
      auto* batch = !entry->ready && entry->pending_message_batch
                        ? entry->pending_message_batch.get()
                        : nullptr;
      if (!batch || batch->projection_sealed || batch->events.empty() ||
          !batch->events.back().wave || batch->events.back().wave->wave_id != wave_id) {
        return false;
      }
      const auto origin = batch->events.back().reservation_origin;
      if (origin != GatewayMessageEventReservationOrigin::kCreated &&
          origin != GatewayMessageEventReservationOrigin::kReused) {
        return false;
      }
      entries.push_back(entry);
      reused.push_back(origin == GatewayMessageEventReservationOrigin::kReused);
    }
  } catch (const std::bad_alloc&) {
    return false;
  }

  for (size_t index = 0; index < sessions.size(); ++index) {
    auto* batch = entries[index]->pending_message_batch.get();
    if (!reused[index]) {
      if (!gateway_release_session_output_with_writer(sessions[index],
                                                      entries[index]->reservation_id, writer)) {
        return false;
      }
      continue;
    }
    const auto removed_text_length = batch->events.back().text_length;
    batch->events.pop_back();
    batch->text_length_total = removed_text_length <= batch->text_length_total
                                   ? batch->text_length_total - removed_text_length
                                   : 0;
    batch->last_append_at_ns = batch->events.empty() ? 0 : batch->events.back().appended_at_ns;
    batch->projection_generation++;
    if (batch->events.empty()) {
      entries[index]->pending_message_batch.reset();
    }
  }
  return true;
}

bool gateway_pending_message_event_batch_status(const GatewaySession* sess, uint64_t reservation_id,
                                                GatewayPendingMessageEventBatchStatus* status) {
  if (!status) {
    return false;
  }
  *status = GatewayPendingMessageEventBatchStatus{};
  const auto* entry = gateway_find_pending_output_entry(sess, reservation_id);
  const auto* batch =
      entry && entry->pending_message_batch ? entry->pending_message_batch.get() : nullptr;
  if (!batch || batch->events.empty()) {
    return false;
  }
  status->event_count = batch->events.size();
  status->text_length_total = batch->text_length_total;
  status->created_at_ns = batch->created_at_ns;
  status->last_append_at_ns = batch->last_append_at_ns;
  status->registered = batch->registered;
  return true;
}

bool gateway_rollback_preencoded_message_event_wave_with_writer(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<bool>& reused, uint64_t wave_id, GatewayOutputWriter writer) {
  std::unordered_set<GatewaySession*> unique_sessions;
  std::vector<GatewayOutputEntry*> entries;
  const auto count = sessions.size();
  if (count == 0 || reservation_ids.size() != count || reused.size() != count || wave_id == 0 ||
      !writer) {
    return false;
  }
  entries.reserve(count);
  unique_sessions.reserve(count);
  for (size_t index = 0; index < count; ++index) {
    auto* sess = sessions[index];
    if (!sess || !unique_sessions.insert(sess).second) {
      return false;
    }
    auto* entry = gateway_find_pending_output_entry(sess, reservation_ids[index]);
    const auto expected_origin = reused[index] ? GatewayMessageEventReservationOrigin::kReused
                                               : GatewayMessageEventReservationOrigin::kCreated;
    if (!entry || !entry->pending_message_batch ||
        entry->pending_message_batch->projection_sealed ||
        entry->pending_message_batch->events.empty() ||
        !entry->pending_message_batch->events.back().wave ||
        entry->pending_message_batch->events.back().wave->wave_id != wave_id ||
        entry->pending_message_batch->events.back().reservation_origin != expected_origin ||
        (!reused[index] && entry->pending_message_batch->events.size() != 1) ||
        (reused[index] && entry->pending_message_batch->projection_generation ==
                              std::numeric_limits<uint64_t>::max())) {
      return false;
    }
    entries.push_back(entry);
  }

  for (size_t index = 0; index < count; ++index) {
    if (!reused[index]) {
      if (!gateway_release_session_output_with_writer(sessions[index], reservation_ids[index],
                                                      writer)) {
        return false;
      }
      continue;
    }
    const auto removed_text_length =
        entries[index]->pending_message_batch->events.back().text_length;
    entries[index]->pending_message_batch->events.pop_back();
    auto* batch = entries[index]->pending_message_batch.get();
    batch->text_length_total = removed_text_length <= batch->text_length_total
                                   ? batch->text_length_total - removed_text_length
                                   : 0;
    batch->last_append_at_ns = batch->events.empty() ? 0 : batch->events.back().appended_at_ns;
    entries[index]->pending_message_batch->projection_generation++;
    if (entries[index]->pending_message_batch->events.empty()) {
      entries[index]->pending_message_batch.reset();
    }
  }
  return true;
}

size_t gateway_pending_message_event_count(const GatewaySession* sess, uint64_t reservation_id) {
  const auto* entry = gateway_find_pending_output_entry(sess, reservation_id);
  return entry && entry->pending_message_batch ? entry->pending_message_batch->events.size() : 0;
}

bool gateway_snapshot_pending_message_event_batch(
    const GatewaySession* sess, uint64_t reservation_id, const std::string& scope_id,
    LPC_INT slot_epoch, GatewayPendingMessageEventProjectionSnapshot* snapshot,
    GatewayPendingMessageEventProjectionColumns* columns) {
  const auto snapshot_started_ns = gateway_session_now_ns();
  const auto* entry = gateway_find_pending_output_entry(sess, reservation_id);
  if (!snapshot || !columns || !sess || sess->session_id.empty() || !entry ||
      !entry->pending_message_batch || entry->pending_message_batch->events.empty() ||
      scope_id.empty() || slot_epoch < 0 ||
      entry->pending_message_batch->projection_generation == 0 ||
      entry->pending_message_batch->slot_server_seq <= 0 ||
      entry->pending_message_batch->slot_sent_at <= 0) {
    return false;
  }

  GatewayPendingMessageEventProjectionSnapshot next_snapshot;
  GatewayPendingMessageEventProjectionColumns next_columns;
  const auto& batch = *entry->pending_message_batch;
  const auto count = batch.events.size();
  std::unordered_map<const GatewayPreencodedMessageEventWave*, size_t> wave_indices;
  try {
    next_snapshot.wave_table.reserve(count);
    next_snapshot.event_wave_indices.reserve(count);
    next_columns.message_seqs.reserve(count);
    next_columns.server_seqs.reserve(count);
    next_columns.message_epochs.reserve(count);
    wave_indices.reserve(count);
    for (const auto& event : batch.events) {
      if (!event.wave || event.wave->scope_type.empty() || event.wave->sent_at <= 0 ||
          event.message_seq <= 0 || event.server_seq <= 0 || event.epoch < 0) {
        return false;
      }
      const auto* wave_key = event.wave.get();
      auto [wave_it, inserted] = wave_indices.emplace(wave_key, next_snapshot.wave_table.size());
      if (inserted) {
        next_snapshot.wave_table.push_back(event.wave);
      }
      next_snapshot.event_wave_indices.push_back(wave_it->second);
      next_columns.message_seqs.push_back(event.message_seq);
      next_columns.server_seqs.push_back(event.server_seq);
      next_columns.message_epochs.push_back(event.epoch);
    }
    next_columns.session_id = sess->session_id;
    next_columns.scope_id = scope_id;
    next_columns.slot_server_seq = batch.slot_server_seq;
    next_columns.slot_epoch = slot_epoch;
    next_columns.slot_sent_at = batch.slot_sent_at;
    if (batch.text_length_total > static_cast<size_t>(std::numeric_limits<LPC_INT>::max())) {
      return false;
    }
    next_snapshot.text_length_total = static_cast<LPC_INT>(batch.text_length_total);
    next_snapshot.generation = batch.projection_generation;
  } catch (const std::exception&) {
    return false;
  }

  *snapshot = std::move(next_snapshot);
  *columns = std::move(next_columns);
  gateway_session_record_latency(
      g_gateway_runtime_counters.room_output_projection_snapshot_ns_total,
      g_gateway_runtime_counters.room_output_projection_snapshot_ns_max,
      g_gateway_runtime_counters.room_output_projection_snapshot_samples,
      gateway_session_now_ns() - snapshot_started_ns);
  return true;
}

bool gateway_prepare_pending_message_event_projection(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns,
    GatewayPendingMessageEventProjectionPrepared* prepared) {
  const auto count = snapshot.event_wave_indices.size();
  if (!prepared || count == 0 || snapshot.wave_table.empty() || snapshot.generation == 0 ||
      columns.session_id.empty() || columns.scope_id.empty() ||
      columns.message_seqs.size() != count || columns.server_seqs.size() != count ||
      columns.message_epochs.size() != count || columns.slot_server_seq <= 0 ||
      columns.slot_epoch < 0 || columns.slot_sent_at <= 0) {
    return false;
  }

  GatewayPendingMessageEventProjectionPrepared next;
  try {
    next.session_id_json.reserve(columns.session_id.size() + 2);
    if (!gateway_append_json_string(columns.session_id.data(), columns.session_id.size(),
                                    &next.session_id_json) ||
        !gateway_encode_inner_json_string_for_outer(columns.scope_id,
                                                    &next.outer_escaped_scope_id_json)) {
      return false;
    }
    // The fixed envelope and batch trailer are smaller than this base. Each
    // event then receives a deliberately conservative 512-byte allowance for
    // literals and all decimal dynamic fields, in addition to the exact
    // escaped stable/scope components below. Therefore an estimate within the
    // configured packet limit proves the final wire also fits without doing
    // the expensive projection on the main thread.
    next.estimated_wire_size = next.session_id_json.size() + 128;
    for (size_t index = 0; index < count; ++index) {
      const auto wave_index = snapshot.event_wave_indices[index];
      if (wave_index >= snapshot.wave_table.size() || !snapshot.wave_table[wave_index] ||
          columns.message_seqs[index] <= 0 || columns.server_seqs[index] <= 0 ||
          columns.message_epochs[index] < 0) {
        return false;
      }
      const auto& wave = *snapshot.wave_table[wave_index];
      const auto& message_template = wave.message_template;
      if (wave.sent_at <= 0 || wave.outer_escaped_scope_type_json.empty() ||
          message_template.outer_escaped_stable_members.empty() ||
          message_template.outer_escaped_reliability_json.empty() ||
          message_template.outer_escaped_priority_json.empty() ||
          (!message_template.collapse_key_json.empty() &&
           message_template.outer_escaped_collapse_key_json.empty())) {
        return false;
      }
      const auto addition = message_template.outer_escaped_stable_members.size() +
                            message_template.outer_escaped_reliability_json.size() +
                            message_template.outer_escaped_priority_json.size() +
                            message_template.outer_escaped_collapse_key_json.size() +
                            wave.outer_escaped_scope_type_json.size() +
                            next.outer_escaped_scope_id_json.size() + 512;
      if (addition > std::numeric_limits<size_t>::max() - next.estimated_wire_size) {
        return false;
      }
      next.estimated_wire_size += addition;
    }
  } catch (const std::exception&) {
    return false;
  }
  *prepared = std::move(next);
  return true;
}

bool gateway_append_outer_escaped_message_event(const GatewayPreencodedMessageEventWave& wave,
                                                std::string_view outer_escaped_scope_id_json,
                                                LPC_INT message_seq, LPC_INT server_seq,
                                                LPC_INT epoch, LPC_INT sent_at, std::string* wire) {
  const auto& message_template = wave.message_template;
  if (!wire || message_template.outer_escaped_stable_members.empty() ||
      wave.outer_escaped_scope_type_json.empty() || message_seq <= 0 || server_seq <= 0 ||
      epoch < 0 || sent_at <= 0) {
    return false;
  }

  wire->push_back('{');
  wire->append(message_template.outer_escaped_stable_members);
  if (!message_template.has_id) {
    wire->append(",\\\"id\\\":\\\"msg_");
    if (!gateway_append_lpc_int(sent_at, wire)) {
      return false;
    }
    wire->push_back('_');
    if (!gateway_append_lpc_int(message_seq, wire)) {
      return false;
    }
    wire->append("\\\"");
  }
  wire->append(",\\\"seq\\\":");
  if (!gateway_append_lpc_int(message_seq, wire)) {
    return false;
  }
  if (!message_template.has_scope) {
    if (outer_escaped_scope_id_json.empty()) {
      return false;
    }
    wire->append(",\\\"scope\\\":{\\\"type\\\":");
    wire->append(wave.outer_escaped_scope_type_json);
    wire->append(",\\\"id\\\":");
    wire->append(outer_escaped_scope_id_json);
    wire->push_back('}');
  }
  if (!message_template.has_causation_id) {
    wire->append(",\\\"causation_id\\\":\\\"cmd_");
    if (!gateway_append_lpc_int(message_seq, wire)) {
      return false;
    }
    wire->append("\\\"");
  }
  if (!message_template.has_correlation_id) {
    wire->append(",\\\"correlation_id\\\":\\\"txn_");
    if (!gateway_append_lpc_int(message_seq, wire)) {
      return false;
    }
    wire->append("\\\"");
  }
  wire->append(",\\\"timestamp\\\":");
  if (!gateway_append_lpc_int(sent_at, wire)) {
    return false;
  }
  wire->append(",\\\"meta\\\":{\\\"server_seq\\\":");
  if (!gateway_append_lpc_int(server_seq, wire)) {
    return false;
  }
  wire->append(",\\\"stream\\\":\\\"message\\\",\\\"epoch\\\":");
  if (!gateway_append_lpc_int(epoch, wire)) {
    return false;
  }
  wire->append(",\\\"reliability\\\":");
  wire->append(message_template.outer_escaped_reliability_json);
  wire->append(",\\\"priority\\\":");
  wire->append(message_template.outer_escaped_priority_json);
  wire->append(",\\\"sent_at\\\":");
  if (!gateway_append_lpc_int(sent_at, wire)) {
    return false;
  }
  if (!message_template.collapse_key_json.empty()) {
    if (message_template.outer_escaped_collapse_key_json.empty()) {
      return false;
    }
    wire->append(",\\\"collapse_key\\\":");
    wire->append(message_template.outer_escaped_collapse_key_json);
  }
  wire->append(",\\\"ttl_ms\\\":");
  if (!gateway_append_lpc_int(message_template.ttl_ms, wire)) {
    return false;
  }
  wire->append("}}");
  return true;
}

bool gateway_encode_pending_message_event_projection_wire(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes) {
  const auto count = snapshot.event_wave_indices.size();
  GatewayPendingMessageEventProjectionPrepared prepared;
  if (!wire_bytes ||
      !gateway_prepare_pending_message_event_projection(snapshot, columns, &prepared)) {
    return false;
  }

  try {
    std::string next;
    next.reserve(prepared.estimated_wire_size);
    next.append("{\"cid\":");
    next.append(prepared.session_id_json);
    next.append(",\"data\":\"");
    next.append(count == 1 ? "\\u001bXKMSGE" : "\\u001bXKBACH{\\\"messages\\\":[");
    for (size_t index = 0; index < count; ++index) {
      const auto& wave = *snapshot.wave_table[snapshot.event_wave_indices[index]];
      if (count > 1) {
        if (index > 0) {
          next.push_back(',');
        }
        next.append("{\\\"type\\\":\\\"MSGE\\\",\\\"payload\\\":");
      }
      if (!gateway_append_outer_escaped_message_event(
              wave, prepared.outer_escaped_scope_id_json, columns.message_seqs[index],
              count == 1 ? columns.slot_server_seq : columns.server_seqs[index],
              columns.message_epochs[index], wave.sent_at, &next)) {
        return false;
      }
      if (count > 1) {
        next.push_back('}');
      }
    }
    if (count > 1) {
      next.append("],\\\"meta\\\":{\\\"server_seq\\\":");
      if (!gateway_append_lpc_int(columns.slot_server_seq, &next)) {
        return false;
      }
      next.append(",\\\"stream\\\":\\\"system\\\",\\\"epoch\\\":");
      if (!gateway_append_lpc_int(columns.slot_epoch, &next)) {
        return false;
      }
      next.append(
          ",\\\"reliability\\\":\\\"important\\\",\\\"priority\\\":"
          "\\\"normal\\\",\\\"sent_at\\\":");
      if (!gateway_append_lpc_int(columns.slot_sent_at, &next)) {
        return false;
      }
      next.append("}}");
    }
    next.append("\\u001b\\n\",\"type\":\"output\"}");
    *wire_bytes = std::move(next);
  } catch (const std::exception&) {
    wire_bytes->clear();
    return false;
  }
  return !wire_bytes->empty();
}

bool gateway_encode_pending_message_event_projection_inner(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* frame) {
  const auto count = snapshot.event_wave_indices.size();
  if (!frame || count == 0 || snapshot.wave_table.empty() || snapshot.generation == 0 ||
      columns.scope_id.empty() || columns.message_seqs.size() != count ||
      columns.server_seqs.size() != count || columns.message_epochs.size() != count ||
      columns.slot_server_seq <= 0 || columns.slot_epoch < 0 || columns.slot_sent_at <= 0) {
    return false;
  }

  std::vector<const GatewayMessageEventTemplate*> templates;
  std::vector<std::string_view> scope_types;
  std::vector<LPC_INT> sent_ats;
  try {
    templates.reserve(count);
    scope_types.reserve(count);
    sent_ats.reserve(count);
    for (const auto wave_index : snapshot.event_wave_indices) {
      if (wave_index >= snapshot.wave_table.size() || !snapshot.wave_table[wave_index]) {
        return false;
      }
      const auto& wave = *snapshot.wave_table[wave_index];
      templates.push_back(&wave.message_template);
      scope_types.emplace_back(wave.scope_type);
      sent_ats.push_back(wave.sent_at);
    }
  } catch (const std::exception&) {
    return false;
  }

  const std::vector<std::string_view> stable_children;
  return gateway_build_preencoded_message_event_batch_frame_impl(
      stable_children, &templates, scope_types, columns.scope_id, columns.message_seqs,
      columns.server_seqs, columns.message_epochs, sent_ats, columns.slot_server_seq,
      columns.slot_epoch, columns.slot_sent_at, frame);
}

bool gateway_prevalidate_pending_message_event_projection_work(
    GatewaySession* sess, GatewayPendingMessageEventProjectionWork* work) {
  GatewayPendingMessageEventProjectionPrepared prepared;
  if (!sess || !work ||
      !gateway_prepare_pending_message_event_projection(work->snapshot, work->columns, &prepared)) {
    return false;
  }
  if (prepared.estimated_wire_size <= g_gateway_max_packet_size) {
    return true;
  }

  // Near the packet limit, resolve the conservative estimate exactly once.
  // Retain a valid exact wire so neither the worker nor an inline fallback has
  // to repeat this exceptional main-thread projection.
  std::string wire_bytes;
  if (!gateway_encode_pending_message_event_projection_wire(work->snapshot, work->columns,
                                                            &wire_bytes)) {
    return false;
  }
  auto wire_output = GatewayWireOutputFactory::locally_encoded_projected_wire(
      sess, work->columns.session_id, std::move(wire_bytes));
  if (!wire_output) {
    return false;
  }
  work->prevalidated_wire_bytes = std::move(*wire_output).release();
  return true;
}

bool gateway_encode_pending_message_event_projection(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes) {
  return gateway_encode_pending_message_event_projection_wire(snapshot, columns, wire_bytes);
}

bool gateway_encode_pending_message_event_projection_inline(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes) {
  const auto cpu_started_ns = get_current_thread_cpu_time_ns();
  const auto projected =
      gateway_encode_pending_message_event_projection(snapshot, columns, wire_bytes);
  gateway_session_record_thread_cpu(
      g_gateway_runtime_counters.room_output_projection_inline_thread_cpu_ns_total,
      g_gateway_runtime_counters.room_output_projection_inline_thread_cpu_ns_max,
      g_gateway_runtime_counters.room_output_projection_inline_thread_cpu_samples,
      g_gateway_runtime_counters.room_output_projection_inline_thread_cpu_unavailable,
      cpu_started_ns);
  return projected;
}

std::optional<GatewayWireOutput> gateway_encode_pending_message_event_projection_output_inline(
    GatewaySession* sess, const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns) {
  std::string wire_bytes;
  if (!gateway_encode_pending_message_event_projection_inline(snapshot, columns, &wire_bytes)) {
    return std::nullopt;
  }
  return GatewayWireOutputFactory::locally_encoded_projected_wire(sess, columns.session_id,
                                                                  std::move(wire_bytes));
}

bool gateway_build_pending_message_event_batch_frame(GatewaySession* sess, uint64_t reservation_id,
                                                     const std::string& scope_id,
                                                     LPC_INT slot_epoch, std::string* frame,
                                                     LPC_INT* event_count,
                                                     LPC_INT* slot_server_seq) {
  GatewayPendingMessageEventProjectionSnapshot snapshot;
  GatewayPendingMessageEventProjectionColumns columns;
  if (!frame || !event_count || !slot_server_seq ||
      !gateway_snapshot_pending_message_event_batch(sess, reservation_id, scope_id, slot_epoch,
                                                    &snapshot, &columns)) {
    return false;
  }
  const auto count = snapshot.event_wave_indices.size();
  if (count > static_cast<size_t>(std::numeric_limits<LPC_INT>::max())) {
    return false;
  }
  if (!gateway_encode_pending_message_event_projection_inner(snapshot, columns, frame)) {
    return false;
  }
  *event_count = static_cast<LPC_INT>(count);
  *slot_server_seq = columns.slot_server_seq;
  return true;
}

int gateway_fill_pending_message_event_batch_with_writer(GatewaySession* sess,
                                                         uint64_t reservation_id,
                                                         const std::string& scope_id,
                                                         LPC_INT slot_epoch,
                                                         GatewayOutputWriter writer) {
  GatewayPendingMessageEventProjectionSnapshot snapshot;
  GatewayPendingMessageEventProjectionColumns columns;
  std::optional<GatewayWireOutput> wire_output;
  try {
    if (!writer || !gateway_snapshot_pending_message_event_batch(sess, reservation_id, scope_id,
                                                                 slot_epoch, &snapshot, &columns)) {
      return 0;
    }
    wire_output =
        gateway_encode_pending_message_event_projection_output_inline(sess, snapshot, columns);
  } catch (const std::exception&) {
    return 0;
  }
  if (!wire_output) {
    return 0;
  }
  const auto already_sealed = gateway_pending_message_event_projection_matches(
      sess, reservation_id, snapshot.generation, true);
  if (already_sealed) {
    const auto watched = g_gateway_session_future_watches.find(reservation_id) !=
                         g_gateway_session_future_watches.end();
    const auto owned_by_wave = std::any_of(
        g_gateway_room_output_waves.begin(), g_gateway_room_output_waves.end(),
        [reservation_id](const auto& wave_entry) {
          return std::any_of(wave_entry.second.items.begin(), wave_entry.second.items.end(),
                             [reservation_id](const GatewayRoomOutputWaveItem& item) {
                               return item.watch.reservation_id == reservation_id;
                             });
        });
    if (watched || owned_by_wave) {
      return 0;
    }
  } else if (!gateway_seal_pending_message_event_projections({sess}, {reservation_id},
                                                             {snapshot.generation})) {
    return 0;
  }
  return wire_output ? gateway_fill_session_wire_output_with_writer(sess, reservation_id,
                                                                    std::move(*wire_output), writer)
                     : 0;
}

bool gateway_fill_pending_message_event_batches_with_writer(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<std::string>& scope_ids, const std::vector<LPC_INT>& slot_epochs,
    GatewayOutputWriter writer, GatewayPendingMessageEventBatchFillResult* result) {
  const auto count = sessions.size();
  std::unordered_set<uint64_t> unique_reservation_ids;
  std::vector<GatewayPendingMessageEventProjectionSnapshot> snapshots;
  std::vector<GatewayPendingMessageEventProjectionColumns> columns;
  std::vector<GatewayWireOutput> wire_outputs;
  std::vector<uint64_t> generations;

  if (!result) {
    return false;
  }
  result->filled.clear();
  result->event_counts.clear();
  result->text_length_totals.clear();
  result->slot_server_seqs.clear();
  if (count == 0 || reservation_ids.size() != count || scope_ids.size() != count ||
      slot_epochs.size() != count || !writer) {
    return false;
  }

  try {
    unique_reservation_ids.reserve(count);
    snapshots.resize(count);
    columns.resize(count);
    wire_outputs.reserve(count);
    generations.reserve(count);
    result->filled.assign(count, false);
    result->event_counts.resize(count);
    result->text_length_totals.resize(count);
    result->slot_server_seqs.resize(count);
    for (size_t index = 0; index < count; ++index) {
      auto* sess = sessions[index];
      std::optional<GatewayWireOutput> wire_output;
      if (!sess || reservation_ids[index] == 0 ||
          !unique_reservation_ids.insert(reservation_ids[index]).second ||
          scope_ids[index].empty() || slot_epochs[index] < 0 ||
          !gateway_snapshot_pending_message_event_batch(sess, reservation_ids[index],
                                                        scope_ids[index], slot_epochs[index],
                                                        &snapshots[index], &columns[index])) {
        result->filled.clear();
        result->event_counts.clear();
        result->text_length_totals.clear();
        result->slot_server_seqs.clear();
        return false;
      }
      result->event_counts[index] =
          static_cast<LPC_INT>(snapshots[index].event_wave_indices.size());
      result->text_length_totals[index] = snapshots[index].text_length_total;
      result->slot_server_seqs[index] = columns[index].slot_server_seq;
      wire_output = gateway_encode_pending_message_event_projection_output_inline(
          sess, snapshots[index], columns[index]);
      if (!wire_output) {
        result->filled.clear();
        result->event_counts.clear();
        result->text_length_totals.clear();
        result->slot_server_seqs.clear();
        return false;
      }
      wire_outputs.push_back(std::move(*wire_output));
      generations.push_back(snapshots[index].generation);
    }
  } catch (const std::exception&) {
    result->filled.clear();
    result->event_counts.clear();
    result->text_length_totals.clear();
    result->slot_server_seqs.clear();
    return false;
  }

  // No recipient may be written until every wire frame is valid and every
  // original FIFO reservation is still pending.
  for (size_t index = 0; index < count; ++index) {
    if (!gateway_session_has_pending_reservation(sessions[index], reservation_ids[index])) {
      result->filled.clear();
      result->event_counts.clear();
      result->text_length_totals.clear();
      result->slot_server_seqs.clear();
      return false;
    }
  }
  if (!gateway_seal_pending_message_event_projections(sessions, reservation_ids, generations)) {
    result->filled.clear();
    result->event_counts.clear();
    result->text_length_totals.clear();
    result->slot_server_seqs.clear();
    return false;
  }

  if (!gateway_stage_session_wire_outputs(sessions, reservation_ids, &wire_outputs)) {
    result->filled.clear();
    result->event_counts.clear();
    result->text_length_totals.clear();
    result->slot_server_seqs.clear();
    return false;
  }
  std::fill(result->filled.begin(), result->filled.end(), true);
  for (auto* sess : sessions) {
    gateway_flush_session_output_fifo_with_writer(sess, writer);
  }
  return true;
}

std::optional<GatewayWireOutput> gateway_prepare_projection_wire(
    GatewaySession* sess,
    const std::shared_ptr<const GatewayPendingMessageEventProjectionWork>& work) {
  if (!sess || !work) {
    return std::nullopt;
  }
  if (!work->prevalidated_wire_bytes.empty()) {
    return GatewayWireOutputFactory::locally_encoded_projected_wire(sess, work->columns.session_id,
                                                                    work->prevalidated_wire_bytes);
  }
  return gateway_encode_pending_message_event_projection_output_inline(sess, work->snapshot,
                                                                       work->columns);
}

bool gateway_submit_pending_message_event_batches_for_objects(
    const std::vector<object_t*>& targets, const std::vector<uint64_t>& reservation_ids,
    const std::vector<std::string>& scope_ids, const std::vector<LPC_INT>& slot_epochs,
    int timeout_ms, GatewayPendingMessageEventBatchOwnerSubmitResult* result) {
  const auto count = targets.size();
  std::vector<GatewaySession*> sessions;
  std::vector<std::shared_ptr<GatewayPendingMessageEventProjectionWork>> works;
  std::vector<std::string> owner_ids;
  std::vector<uint64_t> owner_epochs;
  std::vector<uint64_t> generations;
  std::vector<VMOwnerStringTaskSubmission> submissions;
  std::vector<GatewayWireOutput> inline_wire_outputs;
  std::unordered_set<uint64_t> unique_reservation_ids;

  if (!result) {
    return false;
  }
  *result = {};
  if (!vm_context_is_main_thread() || count == 0 || timeout_ms <= 0 ||
      reservation_ids.size() != count || scope_ids.size() != count || slot_epochs.size() != count) {
    return false;
  }

  try {
    sessions.reserve(count);
    works.reserve(count);
    owner_ids.reserve(count);
    owner_epochs.reserve(count);
    generations.reserve(count);
    submissions.resize(count);
    inline_wire_outputs.reserve(count);
    unique_reservation_ids.reserve(count);
    for (size_t index = 0; index < count; ++index) {
      auto* target = targets[index];
      auto* sess = gateway_find_session_by_object(target);
      auto work = std::make_shared<GatewayPendingMessageEventProjectionWork>();
      if (!gateway_object_valid(target) || !sess || reservation_ids[index] == 0 ||
          !unique_reservation_ids.insert(reservation_ids[index]).second ||
          scope_ids[index].empty() || slot_epochs[index] < 0 ||
          !gateway_snapshot_pending_message_event_batch(sess, reservation_ids[index],
                                                        scope_ids[index], slot_epochs[index],
                                                        &work->snapshot, &work->columns)) {
        return false;
      }
      sessions.push_back(sess);
      works.push_back(std::move(work));
      owner_ids.emplace_back(vm_owner_id(target));
      owner_epochs.push_back(vm_owner_epoch(target));
      generations.push_back(works.back()->snapshot.generation);
    }
    result->submitted.assign(count, false);
    result->filled_inline.assign(count, false);
    result->event_counts.resize(count);
    result->text_length_totals.resize(count);
    result->slot_server_seqs.resize(count);
    result->future_ids.assign(count, 0);
  } catch (const std::exception&) {
    *result = {};
    return false;
  }

  for (size_t index = 0; index < count; ++index) {
    result->event_counts[index] =
        static_cast<LPC_INT>(works[index]->snapshot.event_wave_indices.size());
    result->text_length_totals[index] = works[index]->snapshot.text_length_total;
    result->slot_server_seqs[index] = works[index]->columns.slot_server_seq;
  }

  // Snapshot every recipient before any owner submit or inline fallback can
  // fill a FIFO slot.
  for (size_t index = 0; index < count; ++index) {
    if (!gateway_prevalidate_pending_message_event_projection_work(sessions[index],
                                                                   works[index].get()) ||
        !gateway_session_has_pending_reservation(sessions[index], reservation_ids[index]) ||
        owner_ids[index] != vm_owner_id(targets[index]) ||
        !vm_owner_epoch_matches(targets[index], owner_ids[index].c_str(), owner_epochs[index])) {
      *result = {};
      return false;
    }
  }
  if (!gateway_seal_pending_message_event_projections(sessions, reservation_ids, generations)) {
    *result = {};
    return false;
  }

  bool owner_batch_ready = true;
  for (size_t index = 0; index < count; ++index) {
    const auto submit_started_ns = gateway_session_now_ns();
    const auto work = works[index];
    submissions[index] = vm_owner_submit_frozen_string_task(
        targets[index], "room_output_projection", "pending-message-event",
        [work](std::string* wire_bytes) {
          const auto worker_started_ns = gateway_session_now_ns();
          const auto worker_cpu_started_ns = get_current_thread_cpu_time_ns();
          const auto projected =
              wire_bytes && (!work->prevalidated_wire_bytes.empty()
                                 ? (*wire_bytes = work->prevalidated_wire_bytes, true)
                                 : gateway_encode_pending_message_event_projection(
                                       work->snapshot, work->columns, wire_bytes));
          gateway_session_record_thread_cpu(
              g_gateway_runtime_counters.room_output_projection_worker_thread_cpu_ns_total,
              g_gateway_runtime_counters.room_output_projection_worker_thread_cpu_ns_max,
              g_gateway_runtime_counters.room_output_projection_worker_thread_cpu_samples,
              g_gateway_runtime_counters.room_output_projection_worker_thread_cpu_unavailable,
              worker_cpu_started_ns);
          gateway_session_record_latency(
              g_gateway_runtime_counters.room_output_projection_worker_ns_total,
              g_gateway_runtime_counters.room_output_projection_worker_ns_max,
              g_gateway_runtime_counters.room_output_projection_worker_samples,
              gateway_session_now_ns() - worker_started_ns);
          return projected;
        });
    gateway_session_record_latency(
        g_gateway_runtime_counters.room_output_projection_submit_watch_ns_total,
        g_gateway_runtime_counters.room_output_projection_submit_watch_ns_max,
        g_gateway_runtime_counters.room_output_projection_submit_watch_samples,
        gateway_session_now_ns() - submit_started_ns);
    if (!submissions[index].queued || submissions[index].future_id == 0 ||
        submissions[index].target_owner_epoch != owner_epochs[index]) {
      owner_batch_ready = false;
      break;
    }
  }

  uint64_t room_output_wave_id = 0;
  GatewayRoomOutputWave room_output_wave;
  if (owner_batch_ready) {
    room_output_wave_id = g_gateway_next_room_output_wave_id++;
    if (room_output_wave_id == 0) {
      owner_batch_ready = false;
    } else {
      try {
        room_output_wave.wave_id = room_output_wave_id;
        room_output_wave.items.resize(count);
      } catch (const std::exception&) {
        owner_batch_ready = false;
      }
    }
  }

  size_t registered_count = 0;
  if (owner_batch_ready) {
    for (size_t index = 0; index < count; ++index) {
      if (!gateway_watch_session_future_for_object_internal(
              targets[index], reservation_ids[index], submissions[index].future_id, timeout_ms,
              GatewayFutureOutputKind::kValidatedWire, result->event_counts[index],
              result->slot_server_seqs[index], generations[index], room_output_wave_id, index)) {
        owner_batch_ready = false;
        break;
      }
      ++registered_count;
      const auto watch_it = g_gateway_session_future_watches.find(reservation_ids[index]);
      if (watch_it == g_gateway_session_future_watches.end()) {
        owner_batch_ready = false;
        break;
      }
      room_output_wave.items[index].watch = watch_it->second;
      room_output_wave.items[index].work = works[index];
    }
  }

  if (owner_batch_ready) {
    try {
      owner_batch_ready =
          g_gateway_room_output_waves.emplace(room_output_wave_id, std::move(room_output_wave))
              .second;
    } catch (const std::exception&) {
      owner_batch_ready = false;
    }
  }

  if (owner_batch_ready) {
    for (size_t index = 0; index < count; ++index) {
      result->submitted[index] = true;
      result->future_ids[index] = submissions[index].future_id;
    }
    g_gateway_runtime_counters.room_output_projection_submitted.fetch_add(
        count, std::memory_order_relaxed);
    return true;
  }

  for (size_t index = 0; index < registered_count; ++index) {
    auto detached = gateway_detach_session_future_watch(reservation_ids[index]);
    if (detached) {
      gateway_consume_cancelled_future(detached->future_id, "room output wave watch fallback");
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
    }
  }
  for (size_t index = registered_count; index < submissions.size(); ++index) {
    if (submissions[index].future_id != 0) {
      gateway_consume_cancelled_future(submissions[index].future_id,
                                       "room output wave submission fallback");
    }
  }
  if (room_output_wave_id != 0) {
    g_gateway_room_output_waves.erase(room_output_wave_id);
  }
  g_gateway_runtime_counters.room_output_projection_inline_fallbacks.fetch_add(
      count, std::memory_order_relaxed);

  bool inline_batch_ready = true;
  for (size_t index = 0; index < count; ++index) {
    if (!gateway_pending_message_event_projection_matches(sessions[index], reservation_ids[index],
                                                          generations[index], true)) {
      inline_batch_ready = false;
      break;
    }
    auto wire_output = gateway_prepare_projection_wire(sessions[index], works[index]);
    if (!wire_output) {
      inline_batch_ready = false;
      break;
    }
    inline_wire_outputs.push_back(std::move(*wire_output));
  }
  if (inline_batch_ready) {
    for (size_t index = 0; index < count; ++index) {
      if (!gateway_pending_message_event_projection_matches(sessions[index], reservation_ids[index],
                                                            generations[index], true) ||
          !gateway_session_has_pending_reservation(sessions[index], reservation_ids[index])) {
        inline_batch_ready = false;
        break;
      }
    }
  }
  if (inline_batch_ready) {
    inline_batch_ready =
        gateway_stage_session_wire_outputs(sessions, reservation_ids, &inline_wire_outputs);
    if (inline_batch_ready) {
      for (size_t index = 0; index < count; ++index) {
        result->filled_inline[index] = true;
      }
    }
  }
  if (inline_batch_ready) {
    for (auto* sess : sessions) {
      gateway_flush_session_output_fifo_with_writer(sess, gateway_send_raw_to_fd);
    }
  } else {
    std::fill(result->filled_inline.begin(), result->filled_inline.end(), false);
    g_gateway_runtime_counters.room_output_projection_failed.fetch_add(count,
                                                                       std::memory_order_relaxed);
  }
  return true;
}

int gateway_fill_pending_message_event_batch_for_object(object_t* ob, uint64_t reservation_id,
                                                        const char* scope_id, size_t scope_id_len,
                                                        LPC_INT slot_epoch) {
  if (!vm_context_is_main_thread() || !gateway_object_valid(ob) || !scope_id || scope_id_len == 0) {
    return 0;
  }
  auto* sess = gateway_find_session_by_object(ob);
  return gateway_fill_pending_message_event_batch_with_writer(sess, reservation_id,
                                                              std::string(scope_id, scope_id_len),
                                                              slot_epoch, gateway_send_raw_to_fd);
}

bool gateway_notify_room_output_wave_item(GatewayRoomOutputWaveItem* item, const char* state,
                                          bool require_current) {
  if (!item || item->notification_finalized) {
    return item != nullptr;
  }
  GatewaySession* sess = nullptr;
  object_t* ob = nullptr;
  const auto target_ready =
      require_current ? gateway_session_future_watch_is_current(item->watch, &sess, &ob)
                      : gateway_session_future_watch_cleanup_target(item->watch, &sess, &ob);
  if (!target_ready) {
    return false;
  }
  // Mark before entering LPC: the callback may destruct or disconnect its
  // session and re-enter wave cleanup. The watcher remains the sole terminal
  // consumer, and a re-entrant cleanup must not send the notification twice.
  item->notification_finalized = true;
  const auto callback_ok = gateway_dispatch_future_output_notification(
      ob, item->watch.reservation_id, state, item->watch.event_count, item->watch.slot_server_seq);
  if (!callback_ok) {
    g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(1,
                                                                        std::memory_order_relaxed);
  }
  return callback_ok;
}

bool gateway_release_room_output_wave_item(GatewayRoomOutputWaveItem* item,
                                           GatewaySession* known_session = nullptr) {
  if (!item) {
    return false;
  }
  item->terminal = true;
  item->completed = false;
  item->inline_fallback = false;
  item->wire_bytes.clear();

  if (!item->reservation_closed) {
    auto* sess =
        known_session ? known_session : gateway_session_future_watch_cleanup_session(item->watch);
    if (!sess || !gateway_session_has_pending_reservation(sess, item->watch.reservation_id)) {
      item->reservation_closed = true;
    } else {
      item->reservation_closed =
          gateway_release_session_output(sess, item->watch.reservation_id) != 0 ||
          gateway_force_remove_session_output(sess, item->watch.reservation_id);
    }
  }
  return item->reservation_closed;
}

bool gateway_fail_room_output_wave_item(uint64_t wave_id, size_t item_index,
                                        const GatewaySessionFutureWatch& observed_watch,
                                        const char* reason) {
  auto wave_it = g_gateway_room_output_waves.find(wave_id);
  if (wave_it == g_gateway_room_output_waves.end() || item_index >= wave_it->second.items.size()) {
    return false;
  }

  const auto item_watch = wave_it->second.items[item_index].watch;
  auto detached = gateway_detach_session_future_watch(observed_watch.reservation_id);
  if (detached) {
    gateway_consume_cancelled_future(detached->future_id,
                                     reason && reason[0] ? reason : "room output wave item failed");
    g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
  } else if (!wave_it->second.items[item_index].terminal &&
             vm_owner_future_state(item_watch.future_id) != VM_OWNER_FUTURE_UNKNOWN) {
    gateway_consume_cancelled_future(item_watch.future_id,
                                     reason && reason[0] ? reason : "room output wave item failed");
    g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
  }

  // Future cancellation does not enter LPC, but re-find the wave before any
  // release or notification so this helper stays correct if that changes.
  wave_it = g_gateway_room_output_waves.find(wave_id);
  if (wave_it == g_gateway_room_output_waves.end() || item_index >= wave_it->second.items.size()) {
    return true;
  }
  auto& item = wave_it->second.items[item_index];
  auto* release_session = gateway_session_future_watch_cleanup_session(item.watch);
  gateway_release_room_output_wave_item(&item, release_session);
  const auto all_terminal = gateway_room_output_wave_all_terminal(wave_it->second);
  const auto notify_released = item.reservation_closed && !item.notification_finalized;

  if (all_terminal) {
    gateway_publish_room_output_wave(wave_id);
  } else if (notify_released) {
    // The callback can destruct a target and erase the wave. Do not touch the
    // item or wave after dispatch.
    gateway_notify_room_output_wave_item(&item, "released", false);
  }
  return true;
}

bool gateway_mark_room_output_wave_item_inline_fallback(GatewayRoomOutputWaveItem* item,
                                                        GatewaySession* sess) {
  if (!item || !item->work || !sess || item->reservation_closed ||
      !gateway_session_has_pending_reservation(sess, item->watch.reservation_id) ||
      !gateway_pending_message_event_projection_matches(sess, item->watch.reservation_id,
                                                        item->watch.projection_generation, true)) {
    return false;
  }
  item->terminal = true;
  item->completed = false;
  item->inline_fallback = true;
  item->wire_bytes.clear();
  return true;
}

bool gateway_room_output_wave_all_terminal(const GatewayRoomOutputWave& wave) {
  return !wave.items.empty() && std::all_of(wave.items.begin(), wave.items.end(),
                                            [](const GatewayRoomOutputWaveItem& item) {
                                              return item.terminal;
                                            });
}

size_t gateway_abort_room_output_wave(uint64_t wave_id, const char* reason,
                                      const std::string* skip_release_session) {
  auto wave_it = g_gateway_room_output_waves.find(wave_id);
  if (wave_it == g_gateway_room_output_waves.end()) {
    return 0;
  }
  if (wave_it->second.retry_schedule) {
    g_gateway_room_output_retry_schedule.erase(*wave_it->second.retry_schedule);
    wave_it->second.retry_schedule.reset();
  }
  auto wave = std::move(wave_it->second);
  g_gateway_room_output_waves.erase(wave_it);

  size_t cancelled = 0;
  for (auto& item : wave.items) {
    auto detached = gateway_detach_session_future_watch(item.watch.reservation_id);
    if (detached) {
      gateway_consume_cancelled_future(detached->future_id,
                                       reason && reason[0] ? reason : "room output wave aborted");
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      ++cancelled;
    } else if (!item.terminal &&
               vm_owner_future_state(item.watch.future_id) != VM_OWNER_FUTURE_UNKNOWN) {
      gateway_consume_cancelled_future(item.watch.future_id,
                                       reason && reason[0] ? reason : "room output wave aborted");
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      ++cancelled;
    }
    item.terminal = true;
    item.completed = false;
    item.wire_bytes.clear();
  }

  for (auto& item : wave.items) {
    auto* sess = gateway_find_session(item.watch.session_id.c_str());
    if (item.reservation_closed || !sess ||
        (skip_release_session && item.watch.session_id == *skip_release_session)) {
      continue;
    }
    if (gateway_session_has_pending_reservation(sess, item.watch.reservation_id)) {
      if (!gateway_release_session_output(sess, item.watch.reservation_id)) {
        gateway_force_remove_session_output(sess, item.watch.reservation_id);
      }
    } else {
      gateway_force_remove_session_output(sess, item.watch.reservation_id);
    }
    item.reservation_closed = true;
  }
  for (auto& item : wave.items) {
    gateway_notify_room_output_wave_item(&item, "released", false);
  }
  g_gateway_runtime_counters.room_output_projection_failed.fetch_add(wave.items.size(),
                                                                     std::memory_order_relaxed);
  g_gateway_runtime_counters.room_output_projection_released.fetch_add(wave.items.size(),
                                                                       std::memory_order_relaxed);
  return cancelled;
}

bool gateway_queue_room_output_publish_retry(uint64_t wave_id) {
  auto wave_it = g_gateway_room_output_waves.find(wave_id);
  if (wave_it == g_gateway_room_output_waves.end() ||
      !gateway_room_output_wave_all_terminal(wave_it->second)) {
    return false;
  }
  auto& wave = wave_it->second;
  if (wave.retry_schedule) {
    return true;
  }
  const auto now_ms = gateway_session_now_ms();
  if (wave.retry_started_at_ms == 0) {
    wave.retry_started_at_ms = now_ms;
  }
  if (wave.retry_attempts >= kGatewayRoomOutputRetryMaxAttempts ||
      now_ms - wave.retry_started_at_ms >= kGatewayRoomOutputRetryMaxHoldMs) {
    g_gateway_runtime_counters.room_output_projection_retry_exhausted.fetch_add(
        1, std::memory_order_relaxed);
    gateway_abort_room_output_wave(wave_id, "room output wave publish retry exhausted", nullptr);
    return false;
  }

  const auto shift = std::min<uint32_t>(wave.retry_attempts, 6);
  const auto delay_ms = std::min<uint64_t>(kGatewayRoomOutputRetryBaseDelayMs << shift,
                                           kGatewayRoomOutputRetryMaxDelayMs);
  wave.retry_due_at_ms = now_ms + delay_ms;
  ++wave.retry_attempts;
  try {
    wave.retry_schedule =
        g_gateway_room_output_retry_schedule.emplace(wave.retry_due_at_ms, wave_id);
  } catch (const std::exception&) {
    wave.retry_schedule.reset();
    g_gateway_runtime_counters.room_output_projection_retry_exhausted.fetch_add(
        1, std::memory_order_relaxed);
    gateway_abort_room_output_wave(wave_id, "room output wave retry scheduling failed", nullptr);
    return false;
  }
  g_gateway_runtime_counters.room_output_projection_retry_enqueued.fetch_add(
      1, std::memory_order_relaxed);
  gateway_schedule_future_watch_timer();
  return true;
}

bool gateway_publish_room_output_wave(uint64_t wave_id) {
  auto wave_it = g_gateway_room_output_waves.find(wave_id);
  if (wave_it == g_gateway_room_output_waves.end() ||
      !gateway_room_output_wave_all_terminal(wave_it->second)) {
    return false;
  }
  auto& wave = wave_it->second;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> reservation_ids;
  std::vector<GatewayWireOutput> wire_outputs;
  std::vector<size_t> staged_indices;
  std::unordered_set<GatewaySession*> flush_sessions;
  size_t inline_fallback_count = 0;
  try {
    sessions.reserve(wave.items.size());
    reservation_ids.reserve(wave.items.size());
    wire_outputs.reserve(wave.items.size());
    staged_indices.reserve(wave.items.size());
    flush_sessions.reserve(wave.items.size());
    for (size_t index = 0; index < wave.items.size(); ++index) {
      auto& item = wave.items[index];
      if (item.reservation_closed) {
        continue;
      }
      GatewaySession* sess = nullptr;
      object_t* ob = nullptr;
      if (!gateway_session_future_watch_session_is_current(item.watch, &sess, &ob) ||
          !gateway_pending_message_event_projection_matches(
              sess, item.watch.reservation_id, item.watch.projection_generation, true) ||
          !gateway_session_has_pending_reservation(sess, item.watch.reservation_id)) {
        gateway_release_room_output_wave_item(
            &item, gateway_session_future_watch_cleanup_session(item.watch));
        continue;
      }

      const auto owner_current =
          item.watch.owner_id == vm_owner_id(ob) &&
          vm_owner_epoch_matches(ob, item.watch.owner_id.c_str(), item.watch.owner_epoch);
      auto use_inline =
          item.inline_fallback || !item.completed || !owner_current || item.wire_bytes.empty();
      std::optional<GatewayWireOutput> wire_output;
      if (!use_inline) {
        wire_output = GatewayWireOutputFactory::validated_projected_wire(sess, item.wire_bytes);
        use_inline = !wire_output.has_value();
      }
      if (use_inline) {
        wire_output = gateway_prepare_projection_wire(sess, item.work);
      }
      if (!wire_output) {
        // Nothing has been staged or released yet. A dedicated bounded retry
        // schedule retains the complete wave and every original reservation.
        gateway_queue_room_output_publish_retry(wave_id);
        return false;
      }
      sessions.push_back(sess);
      reservation_ids.push_back(item.watch.reservation_id);
      wire_outputs.push_back(std::move(*wire_output));
      staged_indices.push_back(index);
      flush_sessions.insert(sess);
      if (use_inline) {
        ++inline_fallback_count;
      }
    }
  } catch (const std::exception&) {
    gateway_queue_room_output_publish_retry(wave_id);
    return false;
  }

  if (!sessions.empty() &&
      !gateway_stage_session_wire_outputs(sessions, reservation_ids, &wire_outputs)) {
    gateway_queue_room_output_publish_retry(wave_id);
    return false;
  }
  for (size_t index = 0; index < staged_indices.size(); ++index) {
    auto& item = wave.items[staged_indices[index]];
    item.completed = true;
    item.reservation_closed = true;
    item.wire_bytes.clear();
  }
  if (inline_fallback_count > 0) {
    g_gateway_runtime_counters.room_output_projection_inline_fallbacks.fetch_add(
        inline_fallback_count, std::memory_order_relaxed);
  }

  const auto completed_count = static_cast<size_t>(std::count_if(
      wave.items.begin(), wave.items.end(), [](const GatewayRoomOutputWaveItem& item) {
        return item.completed;
      }));
  const auto released_count = wave.items.size() - completed_count;
  if (wave.retry_schedule) {
    g_gateway_room_output_retry_schedule.erase(*wave.retry_schedule);
    wave.retry_schedule.reset();
  }
  auto completed_wave = std::move(wave);
  g_gateway_room_output_waves.erase(wave_it);
  g_gateway_runtime_counters.room_output_projection_completed.fetch_add(completed_count,
                                                                        std::memory_order_relaxed);
  g_gateway_runtime_counters.room_output_projection_released.fetch_add(released_count,
                                                                       std::memory_order_relaxed);
  g_gateway_runtime_counters.room_output_projection_failed.fetch_add(released_count,
                                                                     std::memory_order_relaxed);
  for (auto* sess : flush_sessions) {
    gateway_flush_session_output_fifo_with_writer(sess, gateway_send_raw_to_fd);
  }
  for (auto& item : completed_wave.items) {
    gateway_notify_room_output_wave_item(&item, item.completed ? "completed" : "released", false);
  }
  return true;
}

void gateway_process_room_output_publish_retries(uint64_t now_ms) {
  const auto started_at_ns = gateway_session_now_ns();
  size_t examined = 0;
  bool wall_budget_hit = false;
  while (examined < kGatewayRoomOutputRetryBudget &&
         !g_gateway_room_output_retry_schedule.empty()) {
    if (gateway_session_now_ns() - started_at_ns >= kGatewayRoomOutputRetryWallBudgetNs) {
      wall_budget_hit = true;
      break;
    }
    auto scheduled = g_gateway_room_output_retry_schedule.begin();
    if (scheduled->first > now_ms) {
      break;
    }
    const auto wave_id = scheduled->second;
    g_gateway_room_output_retry_schedule.erase(scheduled);
    auto wave_it = g_gateway_room_output_waves.find(wave_id);
    if (wave_it == g_gateway_room_output_waves.end()) {
      ++examined;
      continue;
    }
    wave_it->second.retry_schedule.reset();
    ++examined;
    g_gateway_runtime_counters.room_output_projection_retry_attempted.fetch_add(
        1, std::memory_order_relaxed);
    if (now_ms - wave_it->second.retry_started_at_ms >= kGatewayRoomOutputRetryMaxHoldMs) {
      g_gateway_runtime_counters.room_output_projection_retry_exhausted.fetch_add(
          1, std::memory_order_relaxed);
      gateway_abort_room_output_wave(wave_id, "room output wave retry deadline exceeded", nullptr);
      continue;
    }
    gateway_publish_room_output_wave(wave_id);
  }
  if (wall_budget_hit) {
    g_gateway_runtime_counters.room_output_projection_retry_wall_budget_hits.fetch_add(
        1, std::memory_order_relaxed);
  } else if (examined >= kGatewayRoomOutputRetryBudget &&
             !g_gateway_room_output_retry_schedule.empty() &&
             g_gateway_room_output_retry_schedule.begin()->first <= now_ms) {
    g_gateway_runtime_counters.room_output_projection_retry_budget_hits.fetch_add(
        1, std::memory_order_relaxed);
  }
}

void gateway_cancel_room_output_wave_session_items(const std::string& session_id,
                                                   GatewaySession* sess, const char* reason,
                                                   bool release_reservations) {
  std::vector<uint64_t> wave_ids;
  for (const auto& [wave_id, wave] : g_gateway_room_output_waves) {
    if (std::any_of(wave.items.begin(), wave.items.end(),
                    [&session_id](const GatewayRoomOutputWaveItem& item) {
                      return item.watch.session_id == session_id;
                    })) {
      wave_ids.push_back(wave_id);
    }
  }

  for (const auto wave_id : wave_ids) {
    auto wave_it = g_gateway_room_output_waves.find(wave_id);
    if (wave_it == g_gateway_room_output_waves.end()) {
      continue;
    }
    std::vector<GatewaySessionFutureWatch> release_notifications;
    for (auto& item : wave_it->second.items) {
      if (item.watch.session_id != session_id) {
        continue;
      }
      auto detached = gateway_detach_session_future_watch(item.watch.reservation_id);
      if (detached) {
        gateway_consume_cancelled_future(detached->future_id, reason);
        g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      } else if (!item.terminal &&
                 vm_owner_future_state(item.watch.future_id) != VM_OWNER_FUTURE_UNKNOWN) {
        gateway_consume_cancelled_future(item.watch.future_id, reason);
        g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      }
      item.terminal = true;
      item.completed = false;
      item.wire_bytes.clear();
      if (release_reservations && sess) {
        if (gateway_session_has_pending_reservation(sess, item.watch.reservation_id)) {
          item.reservation_closed =
              gateway_release_session_output(sess, item.watch.reservation_id) != 0 ||
              gateway_force_remove_session_output(sess, item.watch.reservation_id);
        } else {
          item.reservation_closed = true;
        }
      } else if (!release_reservations) {
        // The caller immediately discards the dying session FIFO. Keep this
        // wave from writing that session while the remaining recipients drain.
        item.reservation_closed = true;
      }
      GatewaySession* notification_session = nullptr;
      object_t* notification_target = nullptr;
      if (!item.notification_finalized &&
          gateway_session_future_watch_cleanup_target(item.watch, &notification_session,
                                                      &notification_target)) {
        item.notification_finalized = true;
        release_notifications.push_back(item.watch);
      }
    }
    for (const auto& notification : release_notifications) {
      GatewaySession* notification_session = nullptr;
      object_t* notification_target = nullptr;
      if (gateway_session_future_watch_cleanup_target(notification, &notification_session,
                                                      &notification_target) &&
          !gateway_dispatch_future_output_notification(
              notification_target, notification.reservation_id, "released",
              notification.event_count, notification.slot_server_seq)) {
        g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(
            1, std::memory_order_relaxed);
      }
    }
    gateway_publish_room_output_wave(wave_id);
  }
}

int gateway_process_room_output_wave_watch(const GatewaySessionFutureWatch& watch,
                                           uint64_t now_ms) {
  auto completion_cpu_started_ns = get_current_thread_cpu_time_ns();
  auto wave_it = g_gateway_room_output_waves.find(watch.room_output_wave_id);
  if (wave_it == g_gateway_room_output_waves.end() ||
      watch.room_output_wave_index >= wave_it->second.items.size()) {
    auto detached = gateway_detach_session_future_watch(watch.reservation_id);
    if (detached) {
      gateway_consume_cancelled_future(detached->future_id, "room output wave missing");
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
    }
    auto* sess = gateway_find_session(watch.session_id.c_str());
    if (sess && gateway_session_has_pending_reservation(sess, watch.reservation_id)) {
      gateway_release_session_output(sess, watch.reservation_id);
    }
    GatewaySession* notification_session = nullptr;
    object_t* notification_target = nullptr;
    if (gateway_session_future_watch_cleanup_target(watch, &notification_session,
                                                    &notification_target) &&
        !gateway_dispatch_future_output_notification(notification_target, watch.reservation_id,
                                                     "released", watch.event_count,
                                                     watch.slot_server_seq)) {
      g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(
          1, std::memory_order_relaxed);
    }
    g_gateway_runtime_counters.room_output_projection_failed.fetch_add(1,
                                                                       std::memory_order_relaxed);
    g_gateway_runtime_counters.room_output_projection_released.fetch_add(1,
                                                                         std::memory_order_relaxed);
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
    return 1;
  }
  auto& item = wave_it->second.items[watch.room_output_wave_index];
  GatewaySession* sess = nullptr;
  object_t* ob = nullptr;
  const auto watch_matches =
      item.watch.future_id == watch.future_id && item.watch.reservation_id == watch.reservation_id;
  const auto session_current = gateway_session_future_watch_session_is_current(watch, &sess, &ob);
  const auto projection_current =
      session_current &&
      gateway_pending_message_event_projection_matches(sess, watch.reservation_id,
                                                       watch.projection_generation, true) &&
      gateway_session_has_pending_reservation(sess, watch.reservation_id);
  if (!watch_matches || !projection_current) {
    gateway_fail_room_output_wave_item(watch.room_output_wave_id, watch.room_output_wave_index,
                                       watch,
                                       watch_matches ? "room output wave live validation failed"
                                                     : "room output wave watch identity failed");
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
    return 1;
  }

  const auto owner_current = watch.owner_id == vm_owner_id(ob) &&
                             vm_owner_epoch_matches(ob, watch.owner_id.c_str(), watch.owner_epoch);
  if (!owner_current) {
    auto detached = gateway_detach_session_future_watch(watch.reservation_id);
    if (detached) {
      gateway_consume_cancelled_future(detached->future_id, "room output wave owner stale");
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
    }
    const auto fallback_ready = gateway_mark_room_output_wave_item_inline_fallback(&item, sess);
    if (!fallback_ready) {
      gateway_release_room_output_wave_item(&item, sess);
    }
    const auto all_terminal = gateway_room_output_wave_all_terminal(wave_it->second);
    const auto notify_released = !fallback_ready && item.reservation_closed;
    if (all_terminal) {
      gateway_publish_room_output_wave(watch.room_output_wave_id);
    } else if (notify_released) {
      gateway_notify_room_output_wave_item(&item, "released", false);
    }
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
    return 1;
  }

  auto future_state = vm_owner_future_state(watch.future_id);
  if (future_state == VM_OWNER_FUTURE_PENDING && now_ms < watch.deadline_ms) {
    if (gateway_requeue_session_future_watch(watch.reservation_id)) {
      return 0;
    }
    gateway_fail_room_output_wave_item(watch.room_output_wave_id, watch.room_output_wave_index,
                                       watch, "room output wave watch requeue failed");
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
    return 1;
  }

  if (future_state == VM_OWNER_FUTURE_PENDING) {
    auto* timed_out =
        vm_owner_future_timeout(watch.future_id, "gateway room output wave timed out");
    const auto terminal_changed = gateway_future_mapping_flag(timed_out, "terminal_changed");
    free_mapping(timed_out);
    if (terminal_changed) {
      g_gateway_runtime_counters.future_watches_timed_out.fetch_add(1, std::memory_order_relaxed);
    }
  }
  const auto take_started_ns = gateway_session_now_ns();
  auto output_future = vm_owner_future_take_string(watch.future_id);
  const auto take_finished_ns = gateway_session_now_ns();
  gateway_session_record_latency(g_gateway_runtime_counters.future_watch_take_ns_total,
                                 g_gateway_runtime_counters.future_watch_take_ns_max,
                                 g_gateway_runtime_counters.future_watch_take_samples,
                                 take_finished_ns - take_started_ns);
  if (output_future.terminal_at_ns > 0 && take_started_ns >= output_future.terminal_at_ns) {
    gateway_session_record_latency(g_gateway_runtime_counters.future_watch_terminal_lag_ns_total,
                                   g_gateway_runtime_counters.future_watch_terminal_lag_ns_max,
                                   g_gateway_runtime_counters.future_watch_terminal_lag_samples,
                                   take_started_ns - output_future.terminal_at_ns);
  }
  gateway_detach_session_future_watch(watch.reservation_id);
  item.terminal = true;
  item.completed = output_future.state == VM_OWNER_FUTURE_COMPLETED &&
                   output_future.string_result && !output_future.value.empty();
  if (item.completed) {
    item.inline_fallback = false;
    item.wire_bytes = std::move(output_future.value);
    g_gateway_runtime_counters.future_watches_completed.fetch_add(1, std::memory_order_relaxed);
  } else {
    g_gateway_runtime_counters.future_watches_failed.fetch_add(1, std::memory_order_relaxed);
    if (!gateway_mark_room_output_wave_item_inline_fallback(&item, sess)) {
      gateway_release_room_output_wave_item(&item, sess);
    }
  }

  const auto all_terminal = gateway_room_output_wave_all_terminal(wave_it->second);
  const auto notify_released = !item.completed && item.reservation_closed;
  if (notify_released) {
    gateway_notify_room_output_wave_item(&item, "released", false);
  }
  if (all_terminal) {
    const auto publish_started_ns = gateway_session_now_ns();
    gateway_publish_room_output_wave(watch.room_output_wave_id);
    gateway_session_record_latency(
        g_gateway_runtime_counters.room_output_projection_publish_ns_total,
        g_gateway_runtime_counters.room_output_projection_publish_ns_max,
        g_gateway_runtime_counters.room_output_projection_publish_samples,
        gateway_session_now_ns() - publish_started_ns);
  }
  gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
  return 1;
}
