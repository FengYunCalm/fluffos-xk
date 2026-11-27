#include "base/internal/stralloc.h"

#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <climits>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <functional>
#include <sstream>
#include <string_view>

#include "base/internal/debugmalloc.h"
#include "base/internal/log.h"
#include "base/internal/outbuf.h"
#include "base/internal/rc.h"
#include "base/internal/md.h"

#include <fmt/format.h>

/* used temporarily by SVALUE_STRLEN() */
FLUFFOS_VM_THREAD_LOCAL unsigned int svalue_strlen_size;

#ifdef NOISY_DEBUG
void bp(void) {}
#endif
/*
   this code is not the same as the original code.  I cleaned it up to
   use structs to: 1) make it easier to check the driver for memory leaks
   (using MallocDebug on a NeXT) and 2) because it looks cleaner this way.
   --Truilkan@TMI 92/04/19

   modified to make calls to strlen() unnecessary and to remove superfluous
   calls to findblock().  -- Truilkan@TMI, 1992/08/05
*/

/*
 * stralloc.c - string management.
 *
 * All strings are stored in an extensible hash table, with reference counts.
 * free_string decreases the reference count; if it gets to zero, the string
 * will be deallocated.  add_string increases the ref count if it finds a
 * matching string, or allocates it if it cant.  There is no way to allocate
 * a string of a particular size to fill later (hash wont work!), so you'll
 * have to copy things from a static (or malloced and later freed) buffer -
 * that is, if you want to avoid space leaks...
 *
 * Current overhead:
 *      sizeof(block_t) per string (string pointer, next pointer, and a short
 *  for refs). Strings are nearly all fairly short, so this is a significant
 *  overhead - there is also the 4 byte malloc overhead and the fact that
 *  malloc generally allocates blocks which are a power of 2 (should write my
 *      own best-fit malloc specialised to strings); then again, GNU malloc
 *      is bug free...
 */

/*
 * there is also generic hash table management code, but strings can be shared
 * (that was the point of this code), will be unique in the table,
 * require a reference count, and are malloced, copied and freed at
 * will by the string manager.  Besides, I wrote this code first :-).
 * Look at htable.c for the other code.  It uses the Hash() function
 * defined here, and requires hashed objects to have a pointer to the
 * next element in the chain (which you specify when you call the functions).
 */

std::atomic<uint64_t> num_distinct_strings{0};
std::atomic<uint64_t> bytes_distinct_strings{0};
std::atomic<uint64_t> overhead_bytes{0};
std::atomic<uint64_t> allocd_strings{0};
std::atomic<uint64_t> allocd_bytes{0};
std::atomic<uint64_t> search_len{0};
std::atomic<uint64_t> num_str_searches{0};

/* The table is split across this many locks. A bucket belongs to exactly one
 * shard, so an operation only ever holds one shard lock; whole-table walks lock
 * every shard in ascending order. */
constexpr int kStringShardCount = 64;

static_assert((kStringShardCount & (kStringShardCount - 1)) == 0,
              "shard count must be a power of two");

#define StrHash(s) (locate_string(s))

#define hfindblock(s, h) sfindblock(s, (h) = StrHash(s))
#define findblock(s) sfindblock(s, StrHash(s))

static block_t* sfindblock(const char* /*s*/, int /*h*/);

/*
 * hash table - list of pointers to heads of string chains.
 * Each string in chain has a pointer to the next string and a
 * reference count (char *, int) stored just before the start of the string.
 * HTABLE_SIZE is in config.h, and should be a prime, probably between
 * 1000 and 5000.
 */

static block_t** base_table = (block_t**)nullptr;
static int htable_size;
static int htable_size_minus_one;
/* Each shard holds its own lock on its own cache line: adjacent shards sharing
 * a line make unrelated buckets contend for the same line (false sharing). */
struct alignas(64) StrallocShardLock {
  std::mutex mu;
};

static std::array<StrallocShardLock, kStringShardCount> shard_locks;

static std::mutex& string_shard(int h) {
  return shard_locks[static_cast<size_t>(h) & (kStringShardCount - 1)].mu;
}

/* A stored string is truncated to __MAX_STRING_LENGTH__, so the lookup key is
 * bounded the same way BEFORE hashing: hashing the untruncated text would put
 * an over-long lookup in a different bucket than the string it should match. */
static size_t bounded_string_length(const char* s) {
  const int configured_limit = CONFIG_INT(__MAX_STRING_LENGTH__);
  const size_t limit = configured_limit > 0 ? static_cast<size_t>(configured_limit) : SIZE_MAX;
  return strnlen(s, limit);
}

static int bounded_string_hash(const char* s, size_t length) {
  return static_cast<int>(std::hash<std::string_view>{}(std::string_view(s, length)) &
                          (htable_size_minus_one));
}

/* Length and bucket of a lookup key, computed from one read of the configured
 * limit so the caller never has to re-derive either under the shard lock. */
static int locate_string(const char* s) {
  return bounded_string_hash(s, bounded_string_length(s));
}

/* Locks every shard in ascending order; whole-table walks and the boot path use
 * this so two of them can never deadlock against each other. */
class AllStringShardsLocked {
 public:
  AllStringShardsLocked() {
    for (auto& shard : shard_locks) {
      shard.mu.lock();
    }
  }
  ~AllStringShardsLocked() {
    for (auto it = shard_locks.rbegin(); it != shard_locks.rend(); ++it) {
      it->mu.unlock();
    }
  }
  AllStringShardsLocked(const AllStringShardsLocked&) = delete;
  AllStringShardsLocked& operator=(const AllStringShardsLocked&) = delete;
};

static block_t* alloc_new_shared_string(const char* /*string*/, int /*len*/, int /*h*/,
                                        const char* /*why*/);

void init_strings() {
  AllStringShardsLocked lock;
  int x, y;

  /* ensure that htable size is a power of 2 */
  y = CONFIG_INT(__SHARED_STRING_HASH_TABLE_SIZE__);
  // #1247 STRALLOC-1: cap the round-up at 2^30: a larger configured value
  // would shift past 2^31 and overflow signed int (UB), spinning this loop
  // forever at boot.
  for (htable_size = 1; htable_size < y && htable_size < (1 << 30); htable_size <<= 1) {
  }
  CONFIG_INT(__SHARED_STRING_HASH_TABLE_SIZE__) = htable_size;

  htable_size_minus_one = htable_size - 1;
  base_table = reinterpret_cast<block_t**>(
      DCALLOC(htable_size, sizeof(block_t*), TAG_STR_TBL, "init_strings"));
  overhead_bytes += (sizeof(block_t*) * htable_size);

  for (x = 0; x < htable_size; x++) {
    base_table[x] = nullptr;
  }
}

/*
 * Looks for a string in the table.  If it finds it, returns a pointer to
 * the start of the string part, and moves the entry for the string to
 * the head of the pointer chain.  One thing (blech!) - puts the previous
 * pointer on the hash chain into fs_prev.
 */

static block_t* sfindblock(const char* s, int h) {
  block_t *curr, *prev;

  curr = base_table[h];
  prev = nullptr;
  num_str_searches++;

  while (curr) {
    search_len++;

    if (*(STRING(curr)) == *s && !strcmp(STRING(curr), s)) { /* found it */
      if (prev) {                                            /* not at head of list */
        NEXT(prev) = NEXT(curr);
        NEXT(curr) = base_table[h];
        base_table[h] = curr;
      }
      return (curr); /* pointer to string */
    }
    prev = curr;
    curr = NEXT(curr);
  }
  return ((block_t*)nullptr); /* not found */
}

const char* findstring(const char* s) {
  const int bucket = static_cast<int>(StrHash(s));
  std::lock_guard<std::mutex> lock(string_shard(bucket));
  block_t* b;

  if ((b = sfindblock(s, bucket))) {
    return STRING(b);
  }
  return (nullptr);
}

/* alloc_new_string: Make a space for a string.  */

/* len and h are the bounded length and bucket the caller hashed and locked on;
 * this function must not derive either again, or a concurrent config change
 * would file the block under a bucket whose lock it does not hold. */
static block_t* alloc_new_shared_string(const char* string, int len, int h, const char* why) {
  block_t* b;
  int size;
  size = sizeof(block_t) + len + 1;
  b = reinterpret_cast<block_t*>(DMALLOC(size, TAG_SHARED_STRING, why));
  strncpy(STRING(b), string, len);
  STRING(b)
  [len] = '\0'; /* strncpy doesn't put on \0 if 'from' too
                 * long */
  SIZE(b) = (len > UINT_MAX ? UINT_MAX : len);
  REFS(b) = 1;
  b->ascii = MSTR_ASCII_UNKNOWN;  // computed lazily on first EGC query
  md_record_ref_journal(PTR_TO_NODET(b), true, b->refs,
                        "alloc_new_shared_string: " + std::string(why));
  NEXT(b) = base_table[h];
  HASH(b) = h;
  base_table[h] = b;
  ADD_NEW_STRING(SIZE(b), sizeof(block_t));
  ADD_STRING(SIZE(b));
  return (b);
}

const char* int_make_shared_string(const char* str, const char* desc) {
  const size_t len = bounded_string_length(str);
  const int h = bounded_string_hash(str, len);
  std::lock_guard<std::mutex> lock(string_shard(h));
  block_t* b;

  b = sfindblock(str, h);
  if (!b) {
    b = alloc_new_shared_string(str, static_cast<int>(len), h, desc);
  } else {
    if (REFS(b)) {
      REFS(b)++;
      md_record_ref_journal(PTR_TO_NODET(b), true, b->refs,
                            "int_make_shared_string: " + std::string(desc));
    }
    ADD_STRING(SIZE(b));
  }
  NDBG(b);
  return (STRING(b));
}

/*
   ref_string: Fatal to call this function on a string that isn't shared.
*/

const char* int_ref_string(const char* str, const char* desc) {
  const int bucket = HASH(BLOCK(str));
  std::lock_guard<std::mutex> lock(string_shard(bucket));
  block_t* b;

  b = BLOCK(str);
  DEBUG_CHECK1(b != sfindblock(str, bucket),
               "stralloc.c: called ref_string on non-shared string: %s.\n", str);
  if (REFS(b)) {
    REFS(b)++;
    md_record_ref_journal(PTR_TO_NODET(b), true, b->refs, "ref_string: " + std::string(desc));
  }
  NDBG(b);
  ADD_STRING(SIZE(b));
  return str;
}

/* free_string: fatal to call free_string on a non-shared string */
/*
 * free_string - reduce the ref count on a string.  Various sanity
 * checks applied.
 */

void int_free_string(const char* str, const char* desc) {
  const int bucket = HASH(BLOCK(str));
  std::lock_guard<std::mutex> lock(string_shard(bucket));
  block_t **prev, *b;
  int h;

  b = BLOCK(str);
  DEBUG_CHECK1(b != sfindblock(str, bucket),
               "stralloc.c: free_string called on non-shared string: %s.\n", str);

  /*
   * if a string has been ref'd USHRT_MAX times then we assume that its used
   * often enough to justify never freeing it.
   */
  if (!REFS(b)) {
    return;
  }

  REFS(b)--;
  md_record_ref_journal(PTR_TO_NODET(b), false, b->refs, "free_string: " + std::string(desc));
  SUB_STRING(SIZE(b));

  NDBG(b);
  if (REFS(b) > 0) {
    return;
  }

  // h = StrHash(str);
  h = HASH(BLOCK(str));
  prev = base_table + h;
  while ((b = *prev)) {
    if (STRING(b) == str) {
      *prev = NEXT(b);
      break;
    }
    prev = &(NEXT(b));
  }

  DEBUG_CHECK1(!b, "free_string: not found in string table! (\"%s\")\n", str);

  SUB_NEW_STRING(SIZE(b), sizeof(block_t));
  FREE(b);
  CHECK_STRING_STATS;
}

void deallocate_string(char* str) {
  const int bucket = HASH(BLOCK(str));
  std::lock_guard<std::mutex> lock(string_shard(bucket));
  int h;
  block_t *b, **prev;

  h = bucket;
  prev = base_table + h;
  while ((b = *prev)) {
    if (STRING(b) == str) {
      *prev = NEXT(b);
      break;
    }
    prev = &(NEXT(b));
  }
  DEBUG_CHECK1(!b, "stralloc.c: deallocate_string called on non-shared string: %s.\n", str);
  // printf("freeing string: %s\n", str);
  FREE(b);
}

uint64_t add_string_status(outbuffer_t* out, int verbose) {
  AllStringShardsLocked lock;
  const auto distinct_strings = num_distinct_strings.load(std::memory_order_relaxed);
  const auto distinct_bytes = bytes_distinct_strings.load(std::memory_order_relaxed);
  const auto string_overhead = overhead_bytes.load(std::memory_order_relaxed);
  const auto allocated_strings = allocd_strings.load(std::memory_order_relaxed);
  const auto allocated_bytes = allocd_bytes.load(std::memory_order_relaxed);
  if (verbose == 1) {
    outbuf_add(out, "All strings:\n");
    outbuf_add(out, "-------------------------\t Strings    Bytes\n");
  }
  if (verbose != -1) {
    outbuf_addv(out, "%-20s %8" PRIu64 " %8" PRIu64 " + %" PRIu64 " overhead\n", "All strings",
                distinct_strings, distinct_bytes, string_overhead);
  }
  if (verbose == 1) {
    outbuf_addv(out, "Total asked for\t\t\t%8" PRIu64 " %8" PRIu64 "\n", allocated_strings,
                allocated_bytes);
    outbuf_addv(out, "Space actually required/total string bytes %f%%\n",
                allocated_bytes == 0 ? 0.0
                                     : static_cast<double>(distinct_bytes + string_overhead) * 100 /
                                           allocated_bytes);
    const auto searches = num_str_searches.load(std::memory_order_relaxed);
    outbuf_addv(out, "Searches: %" PRIu64 "\tAverage search length: %6.3f\n", searches,
                searches
                    ? static_cast<double>(search_len.load(std::memory_order_relaxed)) / searches
                    : 0.0);

    auto load_factor = distinct_strings * 1.0 / htable_size;
    outbuf_addv(out, "Table size: %d, Load factor: %f\n", htable_size, load_factor);
    if (load_factor > 0.75) {
      outbuf_addv(
          out,
          "String pool is overloaded, please consider increase in the config 'hash table size'!\n");
    }
  }
  return distinct_bytes + string_overhead;
}

#ifdef DEBUGMALLOC_EXTENSIONS
#define DME 0,
#else
#define DME
#endif

/* This stuff needs a bit more work, otherwise FREE_MSTR() will crash on this
malloc_block_t the_null_string_blocks[2] = { { DME 0, 1 }, { DME 0, 0 } };

char *the_null_string = (char *)&the_null_string_blocks[1];
*/

#ifdef DEBUGMALLOC
char* int_new_string(unsigned int size, const char* tag)
#else
char* int_new_string(unsigned int size)
#endif
{
  malloc_block_t* mbt;

  mbt = reinterpret_cast<malloc_block_t*>(
      DMALLOC(size + sizeof(malloc_block_t) + 1, TAG_MALLOC_STRING, tag));
  if (size < UINT_MAX) {
    mbt->size = size;
    ADD_NEW_STRING(size, sizeof(malloc_block_t));
  } else {
    mbt->size = UINT_MAX;
    ADD_NEW_STRING(UINT_MAX, sizeof(malloc_block_t));
  }
  mbt->ref = 1;
  mbt->ascii = MSTR_ASCII_UNKNOWN;  // computed lazily on first EGC query
  ADD_STRING(mbt->size);
  CHECK_STRING_STATS;
  return reinterpret_cast<char*>(mbt + 1);
}

char* extend_string(const char* str, int len) {
  malloc_block_t* mbt;
  const auto oldsize = MSTR_SIZE(str);

  mbt = reinterpret_cast<malloc_block_t*>(DREALLOC(
      MSTR_BLOCK(str), len + sizeof(malloc_block_t) + 1, TAG_MALLOC_STRING, "extend_string"));
  if (len < UINT_MAX) {
    mbt->size = len;
  } else {
    mbt->size = UINT_MAX;
  }
  // The caller is about to write new bytes into the extended buffer, so a
  // previously cached ASCII answer no longer describes the contents.
  mbt->ascii = MSTR_ASCII_UNKNOWN;
  ADD_STRING_SIZE(stralloc_detail::logical_length(mbt->size) -
                  stralloc_detail::logical_length(oldsize));
  CHECK_STRING_STATS;

  return reinterpret_cast<char*>(mbt + 1);
}

#ifdef DEBUGMALLOC
char* int_alloc_cstring(const char* str, const char* tag)
#else
char* int_alloc_cstring(const char* str)
#endif
{
  char* ret;

  ret = reinterpret_cast<char*>(DMALLOC(strlen(str) + 1, TAG_STRING, tag));
  strcpy(ret, str);
  return ret;
}

#ifdef DEBUGMALLOC
char* int_string_copy(const char* const str, const char* desc)
#else
char* int_string_copy(const char* const str)
#endif
{
  // TODO: probabaly not a good idea to have it here.
  auto const configured_max_string_length = CONFIG_INT(__MAX_STRING_LENGTH__);
  size_t max_string_length =
      configured_max_string_length > 0 ? static_cast<size_t>(configured_max_string_length) : 0;
  if (max_string_length > UINT_MAX) {
    max_string_length = UINT_MAX;
  }

  char* p;
  size_t len;

  DEBUG_CHECK(!str, "Null string passed to string_copy.\n");
  len = strlen(str);
  if (len > max_string_length) {
    len = max_string_length;
    p = new_string(static_cast<unsigned int>(len), desc);
    memcpy(p, str, len);
    p[len] = '\0';
  } else {
    p = new_string(static_cast<unsigned int>(len), desc);
    memcpy(p, str, len + 1);
  }
  return p;
}

#ifdef DEBUGMALLOC
char* int_string_unlink(const char* str, const char* desc)
#else
char* int_string_unlink(const char* str)
#endif
{
  malloc_block_t *mbt, *newmbt;

  mbt = ((malloc_block_t*)str) - 1;
  mbt->ref--;

  if (mbt->size == USHRT_MAX) {
    int const l = strlen(str + USHRT_MAX) + USHRT_MAX; /* ouch */

    newmbt = reinterpret_cast<malloc_block_t*>(
        DMALLOC(l + sizeof(malloc_block_t) + 1, TAG_MALLOC_STRING, desc));
    memcpy(reinterpret_cast<char*>(newmbt + 1), reinterpret_cast<char*>(mbt + 1), l + 1);
    newmbt->size = USHRT_MAX;
    ADD_NEW_STRING(USHRT_MAX, sizeof(malloc_block_t));
  } else {
    newmbt = reinterpret_cast<malloc_block_t*>(
        DMALLOC(mbt->size + sizeof(malloc_block_t) + 1, TAG_MALLOC_STRING, desc));
    memcpy(reinterpret_cast<char*>(newmbt + 1), reinterpret_cast<char*>(mbt + 1), mbt->size + 1);
    newmbt->size = mbt->size;
    ADD_NEW_STRING(mbt->size, sizeof(malloc_block_t));
  }
  newmbt->ref = 1;
  // This is the one string-block allocation that goes through raw DMALLOC
  // instead of int_new_string()/alloc_new_shared_string(), so the ascii
  // field is heap garbage unless set here. Garbage that happens to equal
  // MSTR_ASCII_YES on a non-ASCII string would make sizeof() answer from
  // the byte length. UNKNOWN (not a copy of mbt->ascii) because every
  // caller unlinks precisely in order to mutate the bytes next.
  newmbt->ascii = MSTR_ASCII_UNKNOWN;
  CHECK_STRING_STATS;

  return reinterpret_cast<char*>(newmbt + 1);
}

void stralloc_print_entry(std::stringstream& ss, block_t* entry) {
#if defined(DEBUGMALLOC) && defined(DEBUGMALLOC_EXTENSIONS)
  auto* md_entry = PTR_TO_NODET(entry);
  ss << fmt::format(FMT_STRING("{:d},{:d},{:s},{:s},"), md_entry->id, md_entry->size,
                    md_entry->tag == TAG_SHARED_STRING ? "S" : "M", md_entry->desc);
#endif
  ss << fmt::format(FMT_STRING("{:d},{:x},{:d},{:.40s}\n"), entry->refs, entry->hash, entry->size,
                    STRING(entry));
}

void dump_stralloc(outbuffer_t* out) {
  AllStringShardsLocked lock;
  std::stringstream ss;

  ss << "===STRALLOC DUMP: allocd_strings:" << allocd_strings.load(std::memory_order_relaxed)
     << "\n";
  // can't direct output to outbuf since it might realloc
  for (int hsh = 0; hsh < htable_size; hsh++) {
    for (block_t* entry = base_table[hsh]; entry; entry = entry->next) {
      stralloc_print_entry(ss, entry);
    }
  }
  auto res = ss.str();
  if (out) {
    outbuf_add(out, res.c_str());
  } else {
    debug_message("%s", res.c_str());
  }
}
