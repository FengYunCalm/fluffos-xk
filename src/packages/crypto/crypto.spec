string hash(string, string);

string hmac(string, string | buffer, string | buffer);
string pbkdf2(string | buffer, string | buffer, int, int, string);
int crypto_equal(string | buffer, string | buffer);
buffer random_bytes(int);
string base64_encode(string | buffer);
buffer base64_decode(string);
