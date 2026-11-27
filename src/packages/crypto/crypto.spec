string hash(string, string);

string hmac(string, string, string);
string pbkdf2(string, string, int, int, string);
int crypto_equal(string, string);
buffer random_bytes(int);
string base64_encode(string | buffer);
buffer base64_decode(string);
