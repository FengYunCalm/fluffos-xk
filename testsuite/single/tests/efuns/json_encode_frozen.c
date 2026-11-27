void do_tests() {
  mixed nested;
  mixed *decoded_controls;
  mapping value;
  string controls;
  string native_json;
  int index;

  value = ([
    "message": "line 1\nline 2\t\\\"",
    "items": ({ ([ "id": "item/1", "count": 2 ]), 3, 1.25 }),
    "enabled": 1,
  ]);
  native_json = json_encode_frozen(value);
  ASSERT_EQ(json_encode(value), native_json);
  ASSERT_EQ(value, json_decode(native_json));

  controls = sprintf("%c%c%c%c%c", 8, 12, 1, 27, 31);
  native_json = json_encode_frozen(controls);
  ASSERT_EQ("\"\\b\\f\\u0001\\u001b\\u001f\"", native_json);
  ASSERT_EQ(controls, json_decode(native_json));

  controls = "";
  for (index = 1; index < 32; index++)
    controls += sprintf("%c", index);
  native_json = json_encode_frozen(({ controls }));
  decoded_controls = json_decode(native_json);
  ASSERT_EQ(1, sizeof(decoded_controls));
  ASSERT_EQ(controls, decoded_controls[0]);

  ASSERT_EQ(json_encode(({ 0.0, -1.5, 1.23456789 })),
    json_encode_frozen(({ 0.0, -1.5, 1.23456789 })));
  ASSERT_EQ("[]", json_encode_frozen(({})));
  ASSERT_EQ("{}", json_encode_frozen(([])));
  ASSERT_EQ(json_encode(value), json_encode_frozen_or_zero(value));

  nested = 1;
  for (index = 0; index < 20; index++)
    nested = ({ nested });
  ASSERT_EQ(json_encode(nested), json_encode_frozen(nested));
  ASSERT_EQ(nested, json_decode(json_encode_frozen_or_zero(nested)));
  nested = ({ nested });
  ASSERT(catch(json_encode_frozen(nested)));
  ASSERT_EQ(0, json_encode_frozen_or_zero(nested));

  ASSERT(catch(json_encode_frozen(this_object())));
  ASSERT(catch(json_encode_frozen(([ 1: "bad key" ]))));
  ASSERT(catch(json_encode_frozen(allocate_buffer(4))));
  ASSERT_EQ(0, json_encode_frozen_or_zero(this_object()));
  ASSERT_EQ(0, json_encode_frozen_or_zero(([ 1: "bad key" ])));
  ASSERT_EQ(0, json_encode_frozen_or_zero(allocate_buffer(4)));

  // Extreme magnitudes used to be formatted with %f into a fixed 128-byte
  // buffer: 1e200 needed 300+ digits, so the text was cut and no longer parsed
  // back to the value. The shortest round-trip form has no such bound, and the
  // fast path and std/json.c agree on it byte for byte.
  foreach (float extreme in ({ 1e25, 1e-12, 1e200, 1e-200, 1e308, 0.1, 100.0, -2.5e-7 })) {
    native_json = json_encode_frozen(extreme);
    ASSERT2(extreme == json_decode(native_json), native_json);
    ASSERT2(json_encode(extreme) == native_json, native_json);
  }
  ASSERT_EQ("1e+25", json_encode_frozen(1e25));
  ASSERT_EQ("1e-12", json_encode_frozen(1e-12));
  ASSERT_EQ("1e+200", json_encode_frozen(1e200));
  ASSERT_EQ("100.0", json_encode_frozen(100.0));

  // Non-finite floats must encode as null, never as invalid JSON tokens.
  ASSERT_EQ("null", json_encode_frozen(exp(1000.0)));
  ASSERT_EQ("null", json_encode_frozen(-exp(1000.0)));
  ASSERT_EQ("null", json_encode_frozen(exp(1000.0) - exp(1000.0)));
  ASSERT_EQ("[null]", json_encode_frozen(({ exp(1000.0) - exp(1000.0) })));
}
