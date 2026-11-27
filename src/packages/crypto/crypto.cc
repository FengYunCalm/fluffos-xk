/**
 * crypto.c
 *
 * Utilises the OpenSSL crypto library to provide various message digest hashes
 * via a hash() efun.  It works in almost the same manner as the hash function
 * from php, and provides legacy hashes (md4, md5, sha1, ripemd160),
 * SHA-2 family (sha224, sha256, sha384, sha512), and modern hashes 
 * (sha3-224, sha3-256, sha3-384, sha3-512, blake2s256, blake2b512, sm3).
 * You must link against the ssl crypto library (add -lssl -lcrypto to system_libs).
 *
 * Version compatibility:
 * - Legacy algorithms (MD4, MD5, SHA-1, SHA-2, RIPEMD160): OpenSSL 1.0.0+
 * - MD2, MDC2: OpenSSL 1.0.0+ to 2.x (deprecated/removed in OpenSSL 3.0+)
 * - BLAKE2 family: OpenSSL 1.1.0+
 * - SHA-3 family and SM3: OpenSSL 1.1.1+
 *
 * -- coded by Ajandurah@Demonslair (Mark Lyndoe) 10/03/09
 * -- updated to support modern hash algorithms (Matthew Lange) 26/07/25
 */

#include "base/package_api.h"

#include <openssl/opensslconf.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <string>
#include <vector>

#ifndef OPENSSL_NO_SHA
#include <openssl/sha.h>
#endif
#ifndef OPENSSL_NO_MD5
#include <openssl/md5.h>
#endif
#ifndef OPENSSL_NO_MD2
#include <openssl/md2.h>
#endif
#ifndef OPENSSL_NO_MD4
#include <openssl/md4.h>
#endif
#ifndef OPENSSL_NO_MDC2
#include <openssl/mdc2.h>
#endif
#ifndef OPENSSL_NO_RIPEMD160
#include <openssl/ripemd.h>
#endif

/*
 * PBKDF2 cost is linear in the iteration count, so an LPC-supplied count is a
 * direct main-thread stall (and LPC_INT is wider than the int OpenSSL takes,
 * so an unchecked value could also wrap into a negative). 10M still covers
 * every realistic work factor.
 */
constexpr LPC_INT kMaxPbkdf2Iterations = 10000000;

#if defined(F_HMAC) || defined(F_PBKDF2) || defined(F_CRYPTO_EQUAL)
namespace {

/* Keys, salts and digests are raw bytes, so both LPC strings and buffers are
 * accepted; a buffer is the only way to carry an embedded NUL. */
struct ByteSpan {
  const unsigned char* data;
  size_t length;
};

ByteSpan svalue_bytes(const svalue_t* value) {
  if (value->type == T_BUFFER) {
    return ByteSpan{value->u.buf->item, static_cast<size_t>(value->u.buf->size)};
  }
  return ByteSpan{reinterpret_cast<const unsigned char*>(value->u.string), SVALUE_STRLEN(value)};
}

}  // namespace
#endif

#ifdef F_HASH
#if defined(__GNUC__) || defined(__clang__)
#define FLUFFOS_CRYPTO_DIAGNOSTIC_PUSH _Pragma("GCC diagnostic push")
#define FLUFFOS_CRYPTO_IGNORE_DEPRECATED \
  _Pragma("GCC diagnostic ignored \"-Wdeprecated-declarations\"")
#define FLUFFOS_CRYPTO_DIAGNOSTIC_POP _Pragma("GCC diagnostic pop")
#else
#define FLUFFOS_CRYPTO_DIAGNOSTIC_PUSH
#define FLUFFOS_CRYPTO_IGNORE_DEPRECATED
#define FLUFFOS_CRYPTO_DIAGNOSTIC_POP
#endif

static char* hexdump(const unsigned char* data, int len) {
  const char hexchars[] = "0123456789abcdef";
  char *result, *p;

  p = result = new_string(len * 2, "f_hash");

  while (len--) {
    *p++ = hexchars[(*data) >> 4];
    *p++ = hexchars[(*data++) & 0xf];
  }

  *p = '\0';

  return result;
}

/* Modern EVP-based hash function for newer algorithms (Copilot assisted)
 * 
 * Uses OpenSSL's EVP interface to support modern hash algorithms like SHA-3,
 * BLAKE2, and other algorithms not available through direct function calls.
 * The EVP interface is the recommended approach for new algorithms in OpenSSL.
 * 
 * This function provides graceful fallback behavior for older OpenSSL versions:
 * - Returns nullptr if the algorithm is not supported in the current OpenSSL build
 * - The calling code will then show an appropriate error message to the user
 */
static char* evp_hash(const char* algo, const unsigned char* data, int data_len) {
  const EVP_MD* md;
  EVP_MD_CTX* ctx;
  unsigned char hash[EVP_MAX_MD_SIZE];
  unsigned int hash_len;
  char* result = nullptr;

  // Get the message digest algorithm by name (e.g., "sha3-256")
  md = EVP_get_digestbyname(algo);
  if (!md) {
    // Algorithm not found or not supported in this OpenSSL build
    return nullptr;
  }

  // Create a new digest context for this operation
  ctx = EVP_MD_CTX_new();
  if (!ctx) {
    // Memory allocation failed
    return nullptr;
  }

  // Initialize the digest context with the chosen algorithm
  if (EVP_DigestInit_ex(ctx, md, nullptr) != 1) {
    EVP_MD_CTX_free(ctx);
    return nullptr;
  }

  // Process the input data through the hash function
  if (EVP_DigestUpdate(ctx, data, data_len) != 1) {
    EVP_MD_CTX_free(ctx);
    return nullptr;
  }

  // Finalize the hash computation and get the result
  if (EVP_DigestFinal_ex(ctx, hash, &hash_len) != 1) {
    EVP_MD_CTX_free(ctx);
    return nullptr;
  }

  // Clean up the digest context
  EVP_MD_CTX_free(ctx);

  // Convert binary hash to hexadecimal string representation
  result = hexdump(hash, hash_len);
  return result;
}

void f_hash() {
  const char *algo, *data;
  char* result = nullptr;
  int data_len;

  algo = (sp - 1)->u.string;
  data = sp->u.string;
  data_len = SVALUE_STRLEN(sp);

#define DO_HASH_IF(id, func, hash_size)       \
  SAFE(if (strcasecmp(algo, id) == 0) {       \
    unsigned char md[hash_size];              \
    func((unsigned char*)data, data_len, md); \
    result = hexdump(md, hash_size);          \
    goto result;                              \
  })

#define DO_EVP_HASH_IF(id)                                 \
  SAFE(if (strcasecmp(algo, id) == 0) {                    \
    result = evp_hash(id, (unsigned char*)data, data_len); \
    goto result;                                           \
  })

  /* Keep direct legacy calls to preserve MD4/MDC2/RIPEMD compatibility on
   * OpenSSL 3 installations where EVP may require a legacy provider.
   */
  FLUFFOS_CRYPTO_DIAGNOSTIC_PUSH
  FLUFFOS_CRYPTO_IGNORE_DEPRECATED
#ifndef OPENSSL_NO_SHA1
  DO_HASH_IF("sha1", SHA1, SHA_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_MD5
  DO_HASH_IF("md5", MD5, MD5_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_SHA256
  DO_HASH_IF("sha256", SHA256, SHA256_DIGEST_LENGTH);
  DO_HASH_IF("sha224", SHA224, SHA224_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_SHA512
  DO_HASH_IF("sha512", SHA512, SHA512_DIGEST_LENGTH);
  DO_HASH_IF("sha384", SHA384, SHA384_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_MD2
  DO_HASH_IF("md2", MD2, MD2_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_MD4
  DO_HASH_IF("md4", MD4, MD4_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_MDC2
  DO_HASH_IF("mdc2", MDC2, MDC2_DIGEST_LENGTH);
#endif

#ifndef OPENSSL_NO_RIPEMD160
  DO_HASH_IF("ripemd160", RIPEMD160, RIPEMD160_DIGEST_LENGTH);
#endif
  FLUFFOS_CRYPTO_DIAGNOSTIC_POP

  /* Modern hash algorithms using EVP interface */
  /* These algorithms require OpenSSL 1.1.1+ and will gracefully fail on older versions */

  /* SHA-3 family (FIPS 202 standard) - requires OpenSSL 1.1.1+ */
  DO_EVP_HASH_IF("sha3-224");
  DO_EVP_HASH_IF("sha3-256");
  DO_EVP_HASH_IF("sha3-384");
  DO_EVP_HASH_IF("sha3-512");

  /* BLAKE2 family (RFC 7693) - requires OpenSSL 1.1.0+ */
  DO_EVP_HASH_IF("blake2b512");
  DO_EVP_HASH_IF("blake2s256");

  /* Other modern algorithms - SM3 requires OpenSSL 1.1.1+ */
  DO_EVP_HASH_IF("sm3");

result:
  if (!result) {
    error("hash() unknown hash type: %s\n", algo);
  }

  /* Pop the arguments off the stack and push the result */
  pop_n_elems(st_num_arg);
  push_malloced_string(result);
}
#endif

#ifdef F_HMAC
void f_hmac() {
  // hmac(string algorithm, string | buffer key, string | buffer data) -> hex digest
  const ByteSpan data = svalue_bytes(sp);
  const ByteSpan key = svalue_bytes(sp - 1);
  const char* algorithm = (sp - 2)->u.string;

  const EVP_MD* md = EVP_get_digestbyname(algorithm);
  if (md == nullptr) {
    error("hmac() unknown algorithm: %s\n", algorithm);
  }

  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int digest_length = 0;
  if (HMAC(md, key.data, static_cast<int>(key.length), data.data, static_cast<int>(data.length),
           digest, &digest_length) == nullptr) {
    error("hmac() failed for algorithm: %s\n", algorithm);
  }

  char* result = hexdump(digest, static_cast<int>(digest_length));
  pop_n_elems(st_num_arg);
  push_malloced_string(result);
}
#endif

#ifdef F_PBKDF2
void f_pbkdf2() {
  // pbkdf2(string | buffer password, string | buffer salt, int iterations,
  //        int key_length, string algorithm) -> hex key
  const char* algorithm = sp->u.string;
  const LPC_INT key_length = (sp - 1)->u.number;
  const LPC_INT iterations = (sp - 2)->u.number;
  const ByteSpan salt = svalue_bytes(sp - 3);
  const ByteSpan password = svalue_bytes(sp - 4);

  const EVP_MD* md = EVP_get_digestbyname(algorithm);
  if (md == nullptr) {
    error("pbkdf2() unknown algorithm: %s\n", algorithm);
  }
  if (iterations < 1 || iterations > kMaxPbkdf2Iterations) {
    error("pbkdf2() iteration count must be between 1 and %ld\n",
          static_cast<long>(kMaxPbkdf2Iterations));
  }
  if (key_length < 1 || key_length > 1024) {
    error("pbkdf2() key length must be between 1 and 1024 bytes\n");
  }

  std::vector<unsigned char> key(static_cast<size_t>(key_length));
  if (PKCS5_PBKDF2_HMAC(reinterpret_cast<const char*>(password.data),
                        static_cast<int>(password.length), salt.data, static_cast<int>(salt.length),
                        static_cast<int>(iterations), md, static_cast<int>(key_length),
                        key.data()) != 1) {
    error("pbkdf2() failed\n");
  }

  char* result = hexdump(key.data(), static_cast<int>(key.size()));
  pop_n_elems(st_num_arg);
  push_malloced_string(result);
}
#endif

#ifdef F_CRYPTO_EQUAL
void f_crypto_equal() {
  // Constant-time comparison, so it can be used on secrets.
  const ByteSpan b = svalue_bytes(sp);
  const ByteSpan a = svalue_bytes(sp - 1);

  int equal = 0;
  if (a.length == b.length) {
    equal = CRYPTO_memcmp(a.data, b.data, a.length) == 0;
  }

  pop_n_elems(st_num_arg);
  push_number(equal);
}
#endif

#ifdef F_RANDOM_BYTES
void f_random_bytes() {
  const LPC_INT count = sp->u.number;
  if (count < 0 || count > CONFIG_INT(__MAX_BUFFER_SIZE__)) {
    error("random_bytes() size out of range\n");
  }

  buffer_t* buffer = allocate_buffer(static_cast<int>(count));
  if (count > 0 && RAND_bytes(buffer->item, static_cast<int>(count)) != 1) {
    free_buffer(buffer);
    error("random_bytes() could not obtain entropy\n");
  }

  pop_stack();
  push_refed_buffer(buffer);
}
#endif

#ifdef F_BASE64_ENCODE
void f_base64_encode() {
  // Accepts a string (raw bytes) or a buffer.
  const unsigned char* data = nullptr;
  size_t length = 0;
  if (sp->type == T_BUFFER) {
    data = sp->u.buf->item;
    length = sp->u.buf->size;
  } else if (sp->type == T_STRING) {
    data = reinterpret_cast<const unsigned char*>(sp->u.string);
    length = SVALUE_STRLEN(sp);
  } else {
    error("base64_encode() needs a string or a buffer\n");
  }

  if (length > static_cast<size_t>(CONFIG_INT(__MAX_STRING_LENGTH__))) {
    error("base64_encode() input too large\n");
  }
  std::string encoded;
  encoded.resize(4 * ((length + 2) / 3) + 1);
  const int written = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(&encoded[0]), data,
                                      static_cast<int>(length));
  if (written < 0) {
    error("base64_encode() failed\n");
  }

  pop_stack();
  push_malloced_string(string_copy(encoded.c_str(), "base64_encode"));
}
#endif

#ifdef F_BASE64_DECODE
namespace {

bool is_base64_alphabet(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' ||
         c == '/';
}

}  // namespace

void f_base64_decode() {
  const char* input = sp->u.string;
  const size_t length = SVALUE_STRLEN(sp);
  if (length % 4 != 0) {
    error("base64_decode() needs a padded base64 string\n");
  }

  /* EVP_DecodeBlock silently skips whitespace and stops at an embedded '=', so
   * validate the RFC 4648 alphabet and padding here: only the last one or two
   * characters may be '=', and every earlier character must be a data byte. */
  size_t padding = 0;
  if (length > 0 && input[length - 1] == '=') {
    padding = (length > 1 && input[length - 2] == '=') ? 2 : 1;
  }
  for (size_t i = 0; i + padding < length; i++) {
    if (!is_base64_alphabet(static_cast<unsigned char>(input[i]))) {
      error("base64_decode() invalid base64 input\n");
    }
  }

  std::string decoded;
  decoded.resize(length / 4 * 3 + 1);
  const int written =
      EVP_DecodeBlock(reinterpret_cast<unsigned char*>(&decoded[0]),
                      reinterpret_cast<const unsigned char*>(input), static_cast<int>(length));
  if (written < 0) {
    error("base64_decode() invalid base64 input\n");
  }

  // EVP_DecodeBlock always emits whole groups; trailing padding is not data.
  size_t actual = static_cast<size_t>(written);
  if (length > 0 && input[length - 1] == '=') {
    actual--;
    if (length > 1 && input[length - 2] == '=') {
      actual--;
    }
  }
  decoded.resize(actual);

  // Raw bytes, so the result is a buffer: LPC strings cannot carry a NUL.
  buffer_t* buffer = allocate_buffer(static_cast<int>(decoded.size()));
  if (!decoded.empty()) {
    memcpy(buffer->item, decoded.data(), decoded.size());
  }

  pop_stack();
  push_refed_buffer(buffer);
}
#endif
