// Test JSON sefun

void do_tests() {
  string content = "";

  if (!find_object("/std/json")) {
    write("json not loaded, skipped");
    return;
  }
  // TODO: add more test cases

  ASSERT_EQ(0, json_decode("0"));
  ASSERT_EQ(0.0, json_decode("0e0"));
  ASSERT_EQ(0.0, json_decode("0E12328"));
  ASSERT_EQ(to_float(0), json_decode("0.000"));

  // Decoding
  ASSERT_EQ(({ 0, 1, 2, 3, 4, 5, 0, 4, 0.0 }), json_decode("[0,1,2,3,4,5,-0,4,0.0]"));
  ASSERT_EQ(({}), json_decode("[]"));

  ASSERT_EQ("你好", json_decode("\"\\u4f60\\u597d\""));
  ASSERT_EQ("😄", json_decode("\"\\ud83d\\ude04\""));

  // Encoding
  ASSERT_EQ("[1,2,3,4]", json_encode(({ 1, 2, 3, 4 })));

  // null decodes to undefined, at the top level and inside containers.
  ASSERT(undefinedp(json_decode("null")));
  ASSERT(undefinedp(json_decode("[1,null]")[1]));
  ASSERT(undefinedp(json_decode("{\"k\":null}")["k"]));
  ASSERT_EQ(([ "k": 0 ]), json_decode("{\"k\":null}"));

  // Floats keep their exact value through a round trip, and the native
  // encoder agrees with this one.
  ASSERT_EQ("0.1", json_encode(0.1));
  ASSERT_EQ("1.23456789", json_encode(1.23456789));
  ASSERT_EQ(0.1, json_decode(json_encode(0.1)));
  ASSERT_EQ(1.23456789, json_decode(json_encode(1.23456789)));
  ASSERT_EQ(json_encode(({ 0.1, 1.23456789 })), json_encode_frozen(({ 0.1, 1.23456789 })));

  // NaN/Infinity cannot be built from an LPC constant (the compiler rejects a
  // constant division by zero), so the null substitution is covered by the
  // native json_encode_frozen test instead.

  content = read_file("/single/tests/std/test.json");
  ASSERT(content);
  ASSERT(json_encode(json_decode(content)));

  // Handle \e
  content = "\e你好";
  ASSERT_EQ(content, json_decode(json_encode(content)));

  // Handle \x in LPC
  content = "\x1b你好";
  ASSERT_EQ(content, json_decode(json_encode(content)));

  // e2e
  content = read_file("/single/tests/std/test2.json");
  ASSERT(content);
  ASSERT(json_encode(json_decode(content)));

}
