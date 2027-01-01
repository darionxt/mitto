// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of components/webcrypto's rsa_ssa_unittest.cc, rsa_pss_unittest.cc
// and rsa_oaep_unittest.cc.
//
// Upstream: components/webcrypto/algorithms/rsa_ssa_unittest.cc
// Upstream: components/webcrypto/algorithms/rsa_pss_unittest.cc
// Upstream: components/webcrypto/algorithms/rsa_oaep_unittest.cc

#include <stddef.h>
#include <stdint.h>

#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64url.h"
#include "base/containers/span.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "mitto/test/unit_test.h"
#include "mitto/test/webcrypto/key_pair_test_data.h"
#include "mitto/test/webcrypto/test_helpers.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_algorithm_params.h"
#include "mitto/webcrypto/web_crypto_key.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm_params.h"

namespace mitto::webcrypto {

namespace {

constexpr WebCryptoKeyUsageMask kSign = kWebCryptoKeyUsageSign;
constexpr WebCryptoKeyUsageMask kVerify = kWebCryptoKeyUsageVerify;
constexpr WebCryptoKeyUsageMask kEncrypt = kWebCryptoKeyUsageEncrypt;
constexpr WebCryptoKeyUsageMask kDecrypt = kWebCryptoKeyUsageDecrypt;

constexpr std::string_view kUnsupportedModulus =
    "OperationError: The modulus length must be a multiple of 8 bits and "
    ">= 256 and <= 8192";
constexpr std::string_view kBadExponent =
    "OperationError: The \"publicExponent\" must be either 3 or 65537";
constexpr std::string_view kBadUsages =
    "SyntaxError: Cannot create a key using the specified key usages.";
constexpr std::string_view kEmptyUsages =
    "SyntaxError: Usages cannot be empty when creating a key.";

// An RSASSA-PKCS1-v1_5 algorithm.
WebCryptoAlgorithm Ssa(
    WebCryptoAlgorithmId hash = kWebCryptoAlgorithmIdSha256) {
  return CreateRsaHashedImportAlgorithm(kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
                                        hash);
}

WebCryptoAlgorithm GenerateSsa(
    unsigned modulus_length_bits,
    std::string_view public_exponent = "010001",
    WebCryptoAlgorithmId hash = kWebCryptoAlgorithmIdSha256) {
  return CreateRsaHashedKeyGenAlgorithm(kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5,
                                        hash, modulus_length_bits,
                                        public_exponent);
}

WebCryptoAlgorithm Pss(unsigned salt_length_bytes) {
  return WebCryptoAlgorithm(
      kWebCryptoAlgorithmIdRsaPss,
      std::make_unique<WebCryptoRsaPssParams>(salt_length_bytes));
}

WebCryptoAlgorithm Oaep(std::string_view label = "") {
  return WebCryptoAlgorithm(kWebCryptoAlgorithmIdRsaOaep,
                            std::make_unique<WebCryptoRsaOaepParams>(
                                !label.empty(), HexStringToBytes(label)));
}

WebCryptoAlgorithm ImportOaep(
    WebCryptoAlgorithmId hash = kWebCryptoAlgorithmIdSha1) {
  return CreateRsaHashedImportAlgorithm(kWebCryptoAlgorithmIdRsaOaep, hash);
}

WebCryptoKey PublicKey(const WebCryptoAlgorithm& algorithm,
                       WebCryptoKeyUsageMask usages) {
  return ImportKeyOf(kWebCryptoKeyFormatSpki, kPublicKeySpki, algorithm,
                     usages);
}

WebCryptoKey PrivateKey(const WebCryptoAlgorithm& algorithm,
                        WebCryptoKeyUsageMask usages) {
  return ImportKeyOf(kWebCryptoKeyFormatPkcs8, kPrivateKeyPkcs8, algorithm,
                     usages);
}

std::string Base64Url(std::string_view hex) {
  std::string encoded;
  base::Base64UrlEncode(HexStringToBytes(hex),
                        base::Base64UrlEncodePolicy::OMIT_PADDING, &encoded);
  return encoded;
}

// The JWK of the key of kPublicKeySpki, as an export writes it.
std::string PublicJwk(std::string_view alg, std::string_view key_ops) {
  return base::StrCat(
      {R"({"alg":")", alg, R"(","e":"AQAB","ext":true,"key_ops":[)", key_ops,
       R"(],"kty":"RSA","n":")", Base64Url(kPublicKeyModulus), R"("})"});
}

// Members of a JWK and their new values. One without a value goes away.
using JwkChanges =
    std::vector<std::pair<std::string_view, std::optional<std::string>>>;

// What the import of `jwk` with `changes` gives.
std::string ImportChangedJwk(std::string_view jwk,
                             const JwkChanges& changes,
                             const WebCryptoAlgorithm& algorithm,
                             WebCryptoKeyUsageMask usages) {
  std::optional<base::DictValue> members =
      base::JSONReader::ReadDict(jwk, base::JSON_PARSE_RFC);
  if (!members) {
    return "no JSON";
  }
  for (const auto& [name, value] : changes) {
    if (value) {
      members->Set(name, *value);
    } else {
      EXPECT_TRUE(members->Remove(name));
    }
  }
  return ImportJwkStatus(base::WriteJson(*members).value_or(""), algorithm,
                         /*extractable=*/false, usages);
}

// A public key of RS256 that says what it is for.
constexpr std::string_view kVerifyJwk =
    R"({"kty":"RSA","alg":"RS256","use":"sig","ext":false,"e":"AQAB","n":")"
    "qLOyhK-OtQs4cDSoYPFGxJGfMYdjzWxVmMiuSBGh4KvEx-CwgtaTpef87Wdc9GaFEncsDLxk"
    "p0LGxjD1M8jMcvYq6DPEC_JYQumEu3i9v5fAEH1VvbZi9cTg-rmEXLUUjvc5LdOq_5OuHmtm"
    R"(e7PUJHYW1PW6ENTP0ibeiNOfFvs"})";

// A private key of 512 bits.
constexpr std::string_view kSignJwk =
    R"({"kty":"RSA","e":"AQAB",)"
    R"("d":"ZmJJJ3PBfirgPEOb844fI_1_zXn3A09X9fkk-65xeTNo3JeigTPpuB54FC_GXUmq)"
    R"(iXLVx5gynO6cwl9wjxVKYQ",)"
    R"("dp":"DOUuUiDhtjpnCuIjcGRWhQYok8NeUO5XV1Uwx1-DxtU",)"
    R"("dq":"mKOBL1e74J8OuGtW1kc2-s4VEP5Eeiwe__TAeBm-roE",)"
    R"("n":"tFJAFt_UiJsHlRavDgOxOnYKTHkV-cF1aTDtkzNg6WYt9geaPbAvFnR3FVO0BFsl)"
    R"(8tzPzMOTkI_kbOfCfAw3FQ",)"
    R"("p":"7kMQn01JVhyHM7B85hLUuNBDsXiboMc4Di81qmxX7r0",)"
    R"("q":"wb7rEiGxG4CrybVYns9voNQM2NPCuCEgWPLA_vCkuzk",)"
    R"("qi":"6rrPQ4YaOLNGtG7TrLXUR_FSWpOFSUveHTHbFQU6iNU"})";

// RSA-PSS known answer tests:
constexpr std::string_view kKey1 =
    "30819F300D06092A864886F70D010101050003818D0030818902818100A56E4A0E70101758"
    "9A5187DC7EA841D156F2EC0E36AD52A44DFEB1E61F7AD991D8C51056FFEDB162B4C0F283A1"
    "2A88A394DFF526AB7291CBB307CEABFCE0B1DFD5CD9508096D5B2B8B6DF5D671EF6377C092"
    "1CB23C270A70E2598E6FF89D19F105ACC2D3F0CB35F29280E1386B6F64C4EF22E1E1F20D0C"
    "E8CFFB2249BD9A21370203010001";

constexpr std::string_view kKey2 =
    "30819D300D06092A864886F70D010101050003818B0030818702818100BE499B5E7F06C83F"
    "A0293E31465C8EB6B58AF920BAE52A7B5B9BFEB7AA72DB1264112EB3FD431D31A2A7E50941"
    "566929494A0E891ED5613918B4B51B0D1FB97783B26ACF7D0F384CFB35F4D2824F5DD38062"
    "3A26BF180B63961C619DCDB20CAE406F22F6E276C80A37259490CFEB72C1A71A84F1846D33"
    "0877BA3E3101EC9C7B020111";

constexpr std::string_view kNistTestMessage =
    "c7f5270fca725f9bd19f519a8d7cca3cc5c079024029f3bae510f9b02140fe238908e4f6c1"
    "8f07a89c687c8684669b1f1db2baf9251a3c829faccb493084e16ec9e28d58868074a5d622"
    "1667dd6e528d16fe2c9f3db4cfaf6c4dce8c8439af38ceaaaa9ce2ecae7bc8f4a5a55e3bf9"
    "6df9cd575c4f9cb327951b8cdfe4087168";

struct RsaPssKnownAnswer {
  WebCryptoAlgorithmId hash;
  std::string_view key;
  std::string_view message;
  size_t salt_length;
  std::string_view signature;
};

constexpr RsaPssKnownAnswer kRsaPssKnownAnswers[] = {
    // Example 1.1 from pss-vect.txt in
    // ftp://ftp.rsasecurity.com/pub/pkcs/pkcs-1/pkcs-1v2-1-vec.zip
    {kWebCryptoAlgorithmIdSha1, kKey1,
     "cdc87da223d786df3b45e0bbbc721326d1ee2af806cc315475cc6f0d9c66e1b62371d4"
     "5ce2392e1ac92844c310102f156a0d8d52c1f4c40ba3aa65095786cb769757a6563ba9"
     "58fed0bcc984e8b517a3d5f515b23b8a41e74aa867693f90dfb061a6e86dfaaee64472"
     "c00e5f20945729cbebe77f06ce78e08f4098fba41f9d6193c0317e8b60d4b6084acb42"
     "d29e3808a3bc372d85e331170fcbf7cc72d0b71c296648b3a4d10f416295d0807aa625"
     "cab2744fd9ea8fd223c42537029828bd16be02546f130fd2e33b936d2676e08aed1b73"
     "318b750a0167d0",
     20,
     "9074308fb598e9701b2294388e52f971faac2b60a5145af185df5287b5ed2887e57ce7"
     "fd44dc8634e407c8e0e4360bc226f3ec227f9d9e54638e8d31f5051215df6ebb9c2f95"
     "79aa77598a38f914b5b9c1bd83c4e2f9f382a0d0aa3542ffee65984a601bc69eb28deb"
     "27dca12c82c2d4c3f66cd500f1ff2b994d8a4e30cbb33c"},
    // Example 1.4 from pss-vect.txt in
    // ftp://ftp.rsasecurity.com/pub/pkcs/pkcs-1/pkcs-1v2-1-vec.zip
    {kWebCryptoAlgorithmIdSha1, kKey1, "bc656747fa9eafb3f0", 20,
     "4609793b23e9d09362dc21bb47da0b4f3a7622649a47d464019b9aeafe53359c178c91"
     "cd58ba6bcb78be0346a7bc637f4b873d4bab38ee661f199634c547a1ad8442e03da015"
     "b136e543f7ab07c0c13e4225b8de8cce25d4f6eb8400f81f7e1833b7ee6e334d370964"
     "ca79fdb872b4d75223b5eeb08101591fb532d155a6de87"},
    // The next three are from SigVerPSS_186-3.rsp in
    // http://csrc.nist.gov/groups/STM/cavp/documents/dss/186-2rsatestvectors.zip
    {kWebCryptoAlgorithmIdSha256, kKey2, kNistTestMessage, 10,
     "11e169f2fd40b07641b9768a2ab19965fb6c27f10fcf0323fcc6d12eb4f1c06b330dda"
     "a1ea504407afa29de9ebe0374fe9d1e7d0ffbd5fc1cf3a3446e4145415d2ab24f789b3"
     "464c5c43a256bbc1d692cf7f04801dac5bb401a4a03ab7d5728a860c19e1a4dc797ca5"
     "42c8203cec2e601eb0c51f567f2eda022b0b9ebddeeefa"},
    {kWebCryptoAlgorithmIdSha384, kKey2, kNistTestMessage, 10,
     "b281ad934b2775c0cba5fb10aa574d2ed85c7f99b942b78e49702480069362ed394bad"
     "ed55e56cfcbe7b0b8d2217a05a60e1acd725cb09060dfac585bc2132b99b41cdbd530c"
     "69d17cdbc84bc6b9830fc7dc8e1b2412cfe06dcf8c1a0cc3453f93f25ebf10cb0c9033"
     "4fac573f449138616e1a194c67f44efac34cc07a526267"},
    {kWebCryptoAlgorithmIdSha512, kKey2, kNistTestMessage, 10,
     "8ffc38f9b820ef6b080fd2ec7de5626c658d79056f3edf610a295b7b0546f73e01ffdf4d0"
     "070ebf79c33fd86c2d608be9438b3d420d09535b97cd3d846ecaf8f6551cdf93197e9f8fb"
     "048044473ab41a801e9f7fc983c62b324361dade9f71a65952bd35c59faaa4d6ff462f68a"
     "6c4ec0b428aa47336f2178aeb276136563b7d"},
};

struct RsaOaepKnownAnswer {
  std::string_view pubkey;
  std::string_view privkey;
  WebCryptoAlgorithmId hash;
  std::string_view label;
  std::string_view ciphertext;
  std::string_view plaintext;
};

constexpr RsaOaepKnownAnswer kRsaOaepKnownAnswers[] = {
    // Tests for RSA-OAEP Encrypt/Decrypt without a label (the empty string).
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha1, "",
     "443FA1354F1DBC5C007A019CACCF18A3E6F986D7513D787F13DED463239F1833D6E33BFA8"
     "AF034C198B0D903F202F543FEF38FAF54018EB7794B4FE638CA4D87C564B845C0695D7E70"
     "C5D4464BEFF05225E747A6CA096A5E5E634002836D3CCE35713F082B20DCE7BB51324E4C8"
     "9E202E3568E9F403ED864DE751BBE63E09680",
     "666F6F64"},
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha256, "",
     "4EBEBCA7297864FDEA44B3BF0E4D5AC26A8478E63642CED06182597DF247EC9883E72DFDC"
     "4507EE5058C52F6B929FBC34CE1FCF7C4A914D5B0C5C94638BDB0C70618E3F4FE79D29158"
     "5DFD3197C4C16B57213337D12E59FC7A38617A1BE3DD2B09DA518E568712D2E6523F079C1"
     "6EFCE540CAA829C5E39D62D64902A4E9D0BB3",
     "666F6F64"},
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha384, "",
     "67B83119BA513947000F3D7F144408FCBD6B22F93C01671C1E40607972BB991716EAA79B9"
     "6FF8DEF95D8E673697E279096D035BA9ED79B9FCAC933A26FB003941CC8E8749511CEDFFA"
     "CA653769AB5209E414B80D30A0DC44BE72E49A7FE732819C0DA4142FA0810FFF19E56EFB1"
     "4EAA5649398E4C7D920B254CAE54F8019B25A",
     "666F6F64"},
    // Tests for RSA-OAEP with an optional label specified.
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha1, "66656564206D65207365796D6F7572",
     "A27427C7CB3CD5B7D3C432B3F4BE98577B1FFBF302EDEFF0B219CABAB3E42DF7E8E24F9A8"
     "9B387D314B199219F91B7F2CDE8E8D6F461A9495C3B5A398E0F670919EF62CCFF96CCF0FC"
     "AF178E5D898C332AAD342F4C42B3209B10CE04B0D004A3ED2514A707D617A321206C22508"
     "4C1446BF17208C6D278B0EA3F5968D1D44590",
     "666F6F64"},
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha256, "66656564206D65207365796D6F7572",
     "333777A27C14C6186D2E90024507D7BD01D2A23FD462E9DBA6E9E96759A7025F29ABAA40D"
     "F6B3355648AE8FD90CD08D9D92529CAD337A6BED806D19B998E472EC0704205A6B83BDB4D"
     "4F5DB03FFE8BC68B44CA7F723A032161BD5B6D4517D58FAD8F1859676BC15A3BE9D20D78B"
     "11D73F79B23372CF4793F6301F612E820D67A",
     "666F6F64"},
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha384, "66656564206D65207365796D6F7572",
     "686D4B27EBD14F4745FB947459DE0D349E53C115F466245268E5C6B8C48FFFDAFB9C77373"
     "60D850A6865883ADD516E4AFE71AACE2A73083A4D991293D59199639CF27F6DC0799F7856"
     "53C3B1E4213EC277A6FA121F6CD2F81E29F1A35A4604B473983CFEDACB00AA9786E92999D"
     "C9FA9AFDBDBB3F0EB3F49B301C5BFE14974BE",
     "666F6F64"},
    // With RSA-OAEP, an empty message is valid.
    {"30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e7010175"
     "89a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ffedb162b4c0f283"
     "a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8b6df5d671ef6377c"
     "0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f2"
     "0d0ce8cffb2249bd9a21370203010001",
     "30820275020100300d06092a864886f70d01010105000482025f3082025b0201000281810"
     "0a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056"
     "ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d5b2b8"
     "b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35f29280e1386b"
     "6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137020301000102818033a5042a90b27d4f545"
     "1ca9bbbd0b44771a101af884340aef9885f2a4bbe92e894a724ac3c568c8f97853ad07c02"
     "66c8c6a3ca0929f1e8f11231884429fc4d9ae55fee896a10ce707c3ed7e734e44727a3957"
     "4501a532683109c2abacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6"
     "dcee883547c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8"
     "6296b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd3eda"
     "8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa90479b6e48d"
     "e8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f9425452b269a6799fd024028"
     "fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a556f36c4f6e19f554b34c0777"
     "90427bbdd8dd3ede2448328f385d81b30e8e43b2fffa02786197902401a8b38f398fa7120"
     "49898d7fb79ee0a77668791299cdfa09efc0e507acb21ed74301ef5bfd48be455eaeb6e16"
     "78255827580a8e4e8e14151d1510a82a3f2e729024027156aba4126d24a81f3a528cbfb27"
     "f56886f840a9f6e86e17a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb219"
     "0acf832b847f13a3d24a79f4d",
     kWebCryptoAlgorithmIdSha1, "",
     "5E35C080E4A0EBBB5AC8EE44888A6DB6B8C4D05A6427BE0ECBF245A23BCFC4A4A7D9E5466"
     "123511399F5D01A3CF910DD6FEBCA969B23C753A0574163D847E70E7EFBFBBF6CC0154556"
     "0D620F00CFA33AE318AF6090B76E4ADC5FE1686165786F8B7E559156E8AF690D6EF050133"
     "AB5620FAF91B17CF52FED0B57FAC0924F2CC4",
     ""},
};

}  // namespace

TEST(WebCryptoRsaSsaTest, ImportsAndExportsSpki) {
  const WebCryptoKey key = PublicKey(Ssa(), kVerify);
  EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
  const WebCryptoRsaHashedKeyAlgorithmParams* const params =
      key.Algorithm().RsaHashedParams();
  EXPECT_EQ(1024u, params->ModulusLengthBits());
  EXPECT_EQ(HexStringToBytes("010001"), params->PublicExponent());
  EXPECT_EQ(kWebCryptoAlgorithmIdSha256, params->GetHash().Id());
  EXPECT_EQ(kPublicKeySpki, ExportKeyAs(kWebCryptoKeyFormatSpki, key));

  EXPECT_EQ("NotSupportedError: Unsupported export key format for algorithm",
            ExportKeyStatus(kWebCryptoKeyFormatRaw, key));
  EXPECT_EQ("InvalidAccessError: The key is not of the expected type",
            ExportKeyStatus(kWebCryptoKeyFormatPkcs8, key));

  WebCryptoKey kept;
  ASSERT_EQ("Success", ImportKeyStatus(kWebCryptoKeyFormatSpki,
                                       HexStringToBytes(kPublicKeySpki), Ssa(),
                                       /*extractable=*/false, kVerify, &kept));
  EXPECT_FALSE(kept.Extractable());
  EXPECT_EQ("InvalidAccessError: They key is not extractable",
            ExportKeyStatus(kWebCryptoKeyFormatSpki, kept));
}

TEST(WebCryptoRsaSsaTest, ImportsAndExportsPkcs8) {
  const WebCryptoKey key = PrivateKey(Ssa(kWebCryptoAlgorithmIdSha1), kSign);
  EXPECT_EQ(kWebCryptoKeyTypePrivate, key.GetType());
  const WebCryptoRsaHashedKeyAlgorithmParams* const params =
      key.Algorithm().RsaHashedParams();
  EXPECT_EQ(1024u, params->ModulusLengthBits());
  EXPECT_EQ(HexStringToBytes("010001"), params->PublicExponent());
  EXPECT_EQ(kWebCryptoAlgorithmIdSha1, params->GetHash().Id());
  EXPECT_EQ(kPrivateKeyPkcs8, ExportKeyAs(kWebCryptoKeyFormatPkcs8, key));
  EXPECT_EQ("InvalidAccessError: The key is not of the expected type",
            ExportKeyStatus(kWebCryptoKeyFormatSpki, key));
}

// PKCS8 to JWK and back, for a key of each size and without a loss.
TEST(WebCryptoRsaSsaTest, TurnsPrivateKeysIntoJwkAndBack) {
  for (const RsaPrivateKey& test_case : kRsaPrivateKeys) {
    SCOPED_TRACE(base::NumberToString(test_case.modulus_length_bits));
    const WebCryptoKey key =
        ImportKeyOf(kWebCryptoKeyFormatPkcs8, test_case.pkcs8, Ssa(), kSign);
    EXPECT_EQ(test_case.modulus_length_bits,
              key.Algorithm().RsaHashedParams()->ModulusLengthBits());
    const std::string jwk = ExportKeyAs(kWebCryptoKeyFormatJwk, key);
    const WebCryptoKey again =
        ImportKeyOf(kWebCryptoKeyFormatJwk, jwk, Ssa(), kSign);
    EXPECT_EQ(test_case.pkcs8, ExportKeyAs(kWebCryptoKeyFormatPkcs8, again));
    EXPECT_EQ(jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, again));

    const WebCryptoKey from_jwk =
        ImportKeyOf(kWebCryptoKeyFormatJwk, test_case.jwk, Ssa(), kSign);
    EXPECT_EQ(test_case.pkcs8, ExportKeyAs(kWebCryptoKeyFormatPkcs8, from_jwk));
  }
}

// The whole text, in which each member of a private key is.
TEST(WebCryptoRsaSsaTest, ExportsAPrivateJwk) {
  const std::string jwk = base::StrCat(
      {R"({"alg":"RS1","d":"M6UEKpCyfU9UUcqbu9C0R3GhAa-IQ0Cu-YhfKku-kuiU)"
       R"(pySsPFaMj5eFOtB8AmbIxqPKCSnx6PESMYhEKfxNmuVf7olqEM5wfD7X5zTkRyej)"
       R"(lXRQGlMmgxCcKrrKuig8MbS9L1PD7jfjUs7jT55QO9gMBiKtecbc7og1R8ajsyU")"
       R"(,"dp":"KPoTk4ZVvh-KFZy6ylpy6hkMMAieGc0nSlVvNsT24Z9VSzTAd3kEJ7vdjd)"
       R"(Pt4kSDKPOF2Bsw6OQ7L_-gJ4YZeQ","dq":"Gos485j6cSBJiY1_t57gp3ZoeRKZz)"
       R"(foJ78DlB6yyHtdDAe9b_Ui-RV6utuFnglWCdYCo5OjhQVHRUQqCo_LnKQ","e":"A)"
       R"(QAB","ext":true,"key_ops":["sign"],"kty":"RSA","n":")",
       Base64Url(kPublicKeyModulus),
       R"(","p":"5-iUJyCod1Fyc6NWBT6iobwMlKpy1VxuhilrLfyWeUjApyy8zKfqyzV)"
       R"(wbgmh31WhU1vZs8w0Fgs7bc0-2o5kQw","q":"tp3KHPfU1-yB51uQ_MqHSrzeEj_)"
       R"(ScAGAqpBHm25I3o1n7ST58Z2FuidYdPVCzSDccj5pYzZKH5QlRSsmmmeZ_Q","qi")"
       R"(:"JxVqukEm0kqB86Uoy_sn9WiG-ECp9uhuF6RLlP6TGVhLjiL93h5aLjvYqluo2Fh)"
       R"(BlOshkKz4MrhH8To9JKefTQ"})"});
  EXPECT_EQ(jwk,
            ExportKeyAs(kWebCryptoKeyFormatJwk,
                        PrivateKey(Ssa(kWebCryptoAlgorithmIdSha1), kSign)));
}

TEST(WebCryptoRsaSsaTest, ImportsAndExportsPublicJwks) {
  constexpr std::pair<WebCryptoAlgorithmId, std::string_view> kHashes[] = {
      {kWebCryptoAlgorithmIdSha1, "RS1"},
      {kWebCryptoAlgorithmIdSha256, "RS256"},
      {kWebCryptoAlgorithmIdSha384, "RS384"},
      {kWebCryptoAlgorithmIdSha512, "RS512"},
  };
  for (const auto& [hash, alg] : kHashes) {
    SCOPED_TRACE(alg);
    const std::string jwk =
        ExportKeyAs(kWebCryptoKeyFormatJwk, PublicKey(Ssa(hash), kVerify));
    EXPECT_EQ(PublicJwk(alg, R"("verify")"), jwk);
    EXPECT_EQ(kPublicKeySpki,
              ExportKeyAs(kWebCryptoKeyFormatSpki,
                          ImportKeyOf(kWebCryptoKeyFormatJwk, jwk, Ssa(hash),
                                      kVerify)));
  }
}

// BoringSSL makes a modulus of a multiple of 128 bits, and none below 512.
TEST(WebCryptoRsaSsaTest, RoundsTheModulusDown) {
  constexpr std::pair<unsigned, unsigned> kLengths[] = {
      {512, 512}, {632, 512}, {1032, 1024}, {1144, 1024}};
  for (const auto& [asked, given] : kLengths) {
    SCOPED_TRACE(base::NumberToString(asked));
    WebCryptoKey public_key;
    WebCryptoKey private_key;
    ASSERT_EQ("Success", GenerateKeyPairStatus(
                             GenerateSsa(asked), /*extractable=*/false,
                             kSign | kVerify, &public_key, &private_key));
    for (const WebCryptoKey& key : {public_key, private_key}) {
      EXPECT_EQ(given, key.Algorithm().RsaHashedParams()->ModulusLengthBits());
    }
  }
  EXPECT_EQ("OperationError",
            GenerateKeyPairStatus(GenerateSsa(256), false, kSign));
  EXPECT_EQ("OperationError",
            GenerateKeyPairStatus(GenerateSsa(504), false, kSign));
}

TEST(WebCryptoRsaSsaTest, GeneratesKeyPairs) {
  for (const std::string_view exponent :
       {"010001", "03", "000000000000000000000000000000010001"}) {
    SCOPED_TRACE(exponent);
    WebCryptoKey public_key;
    WebCryptoKey private_key;
    ASSERT_EQ("Success",
              GenerateKeyPairStatus(GenerateSsa(2048, exponent),
                                    /*extractable=*/true, kSign | kVerify,
                                    &public_key, &private_key));
    EXPECT_EQ(kWebCryptoKeyTypePublic, public_key.GetType());
    EXPECT_EQ(kWebCryptoKeyTypePrivate, private_key.GetType());
    EXPECT_EQ(kVerify, public_key.Usages());
    EXPECT_EQ(kSign, private_key.Usages());
    for (const WebCryptoKey& key : {public_key, private_key}) {
      EXPECT_TRUE(key.Extractable());
      EXPECT_EQ(2048u, key.Algorithm().RsaHashedParams()->ModulusLengthBits());
      EXPECT_EQ(kWebCryptoAlgorithmIdSha256,
                key.Algorithm().RsaHashedParams()->GetHash().Id());
    }
    // Each goes out and comes in again, and the two belong together.
    const WebCryptoKey public_again = ImportKeyOf(
        kWebCryptoKeyFormatSpki,
        ExportKeyAs(kWebCryptoKeyFormatSpki, public_key), Ssa(), kVerify);
    const WebCryptoKey private_again = ImportKeyOf(
        kWebCryptoKeyFormatPkcs8,
        ExportKeyAs(kWebCryptoKeyFormatPkcs8, private_key), Ssa(), kSign);
    const WebCryptoAlgorithm algorithm =
        CreateAlgorithm(kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5);
    EXPECT_EQ("true",
              VerifyHex(algorithm, public_again,
                        SignHex(algorithm, private_again, "0102"), "0102"));
  }
}

// The public key can be exported all the same.
TEST(WebCryptoRsaSsaTest, GeneratesAPrivateKeyThatStays) {
  WebCryptoKey public_key;
  WebCryptoKey private_key;
  ASSERT_EQ("Success",
            GenerateKeyPairStatus(
                GenerateSsa(1024, "010001", kWebCryptoAlgorithmIdSha1),
                /*extractable=*/false, kSign, &public_key, &private_key));
  EXPECT_TRUE(public_key.Extractable());
  EXPECT_EQ(0, public_key.Usages());
  EXPECT_FALSE(private_key.Extractable());
  EXPECT_EQ(kSign, private_key.Usages());
  // That comes before the wrong format.
  EXPECT_EQ("InvalidAccessError: They key is not extractable",
            ExportKeyStatus(kWebCryptoKeyFormatSpki, private_key));
}

TEST(WebCryptoRsaSsaTest, GeneratesNoKeyOfABadLengthOrExponent) {
  for (const unsigned length : {0u, 248u, 257u, 1023u, 8192u + 8u,
                                std::numeric_limits<unsigned>::max()}) {
    SCOPED_TRACE(base::NumberToString(length));
    EXPECT_EQ(kUnsupportedModulus,
              GenerateKeyPairStatus(GenerateSsa(length), true, kSign));
  }
  // 17 is valid, and refused. Others could hang.
  for (const std::string_view exponent :
       {"", "11", "00", "01", "02", "010000", "010101010101010101",
        "000000000000000000000000000000"}) {
    SCOPED_TRACE(exponent);
    EXPECT_EQ(kBadExponent,
              GenerateKeyPairStatus(GenerateSsa(1024, exponent), true, kSign));
  }
}

TEST(WebCryptoRsaSsaTest, ChecksUsages) {
  for (const WebCryptoKeyUsageMask usages :
       {kDecrypt, kVerify | kDecrypt,
        WebCryptoKeyUsageMask{kWebCryptoKeyUsageWrapKey}}) {
    EXPECT_EQ(kBadUsages,
              GenerateKeyPairStatus(GenerateSsa(256), true, usages));
  }
  EXPECT_EQ(kEmptyUsages, GenerateKeyPairStatus(GenerateSsa(512), true, 0));
  EXPECT_EQ(kEmptyUsages,
            GenerateKeyPairStatus(GenerateSsa(512), true, kVerify));

  const std::vector<uint8_t> spki = HexStringToBytes(kPublicKeySpki);
  const std::vector<uint8_t> pkcs8 = HexStringToBytes(kPrivateKeyPkcs8);
  for (const WebCryptoKeyUsageMask usages :
       {kSign, kSign | kVerify, kEncrypt, kEncrypt | kDecrypt}) {
    EXPECT_EQ(kBadUsages, ImportKeyStatus(kWebCryptoKeyFormatSpki, spki, Ssa(),
                                          false, usages));
    EXPECT_EQ(kBadUsages, ImportChangedJwk(kVerifyJwk, {{"use", std::nullopt}},
                                           Ssa(), usages));
  }
  // A public key may be of no use, and a private one may not.
  EXPECT_EQ("Success",
            ImportKeyStatus(kWebCryptoKeyFormatSpki, spki, Ssa(), true, 0));
  EXPECT_EQ("Success", ImportChangedJwk(kVerifyJwk, {}, Ssa(), 0));
  EXPECT_EQ(kEmptyUsages,
            ImportKeyStatus(kWebCryptoKeyFormatPkcs8, pkcs8, Ssa(), true, 0));
  EXPECT_EQ(kEmptyUsages, ImportChangedJwk(kSignJwk, {}, Ssa(), 0));
  // What is no JWK is found before the usages.
  EXPECT_EQ("DataError: JWK input could not be parsed to a JSON dictionary",
            ImportJwkStatus("hello", Ssa(), true, kVerify | kSign));
}

TEST(WebCryptoRsaSsaTest, VerifiesOnlyTheSignature) {
  const WebCryptoAlgorithm algorithm =
      CreateAlgorithm(kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5);
  const WebCryptoKey public_key =
      PublicKey(Ssa(kWebCryptoAlgorithmIdSha1), kVerify);
  const WebCryptoKey private_key =
      PrivateKey(Ssa(kWebCryptoAlgorithmIdSha1), kSign);
  const std::string_view data = "010203040506070809";
  const std::string signature = SignHex(algorithm, private_key, data);
  EXPECT_EQ("true", VerifyHex(algorithm, public_key, signature, data));
  for (const std::string& bad :
       {signature.substr(2), std::string(), CorruptedHex(signature),
        std::string(2048, '0')}) {
    EXPECT_EQ("false", VerifyHex(algorithm, public_key, bad, data));
  }
  EXPECT_EQ("false",
            VerifyHex(algorithm, public_key, signature, CorruptedHex(data)));
  // The key says the hash, and not the signature.
  EXPECT_EQ("false",
            VerifyHex(algorithm, PublicKey(Ssa(), kVerify), signature, data));

  const WebCryptoAlgorithm other = Oaep();
  EXPECT_EQ("OperationError: Something unexpected happened...",
            SignHex(other, private_key, data));
  EXPECT_EQ("OperationError: Something unexpected happened...",
            VerifyHex(other, public_key, signature, data));
}

TEST(WebCryptoRsaSsaTest, RefusesBadPublicJwks) {
  for (const std::string_view name : {"n", "e"}) {
    SCOPED_TRACE(name);
    EXPECT_EQ(
        base::StrCat(
            {"DataError: The required JWK member \"", name, "\" was missing"}),
        ImportChangedJwk(kVerifyJwk, {{name, std::nullopt}}, Ssa(), kVerify));
    EXPECT_EQ(base::StrCat({"DataError: The JWK member \"", name,
                            "\" could not be base64url decoded or contained "
                            "padding"}),
              ImportChangedJwk(kVerifyJwk, {{name, "Qk3f0DsytU8lfza2au #$%"}},
                               Ssa(), kVerify));
    EXPECT_EQ(
        base::StrCat({"DataError: The JWK \"", name, "\" member was empty."}),
        ImportChangedJwk(kVerifyJwk, {{name, ""}}, Ssa(), kVerify));
  }
}

TEST(WebCryptoRsaSsaTest, RefusesBadPrivateJwks) {
  const std::optional<base::DictValue> good =
      base::JSONReader::ReadDict(kSignJwk, base::JSON_PARSE_RFC);
  ASSERT_TRUE(good.has_value());
  const auto of = [&good](std::string_view name) {
    return *good->FindString(name);
  };
  const auto replaced = [](std::string text, char from, char to) {
    EXPECT_NE(std::string::npos, text.find(from));
    for (char& c : text) {
      c = c == from ? to : c;
    }
    return text;
  };
  const auto outcome = [](const JwkChanges& changes) {
    return ImportChangedJwk(kSignJwk, changes, Ssa(), kSign);
  };

  EXPECT_EQ("Success", outcome({}));
  EXPECT_EQ("DataError", outcome({{"p", of("q")}, {"q", of("p")}}));
  EXPECT_EQ("DataError", outcome({{"p", of("q")},
                                  {"q", of("p")},
                                  {"dp", of("dq")},
                                  {"dq", of("dp")}}));
  // JWK does not ask for these members, and Chrome does.
  EXPECT_EQ("DataError: The required JWK member \"q\" was missing",
            outcome({{"q", std::nullopt},
                     {"dp", std::nullopt},
                     {"dq", std::nullopt},
                     {"qi", std::nullopt}}));
  EXPECT_EQ("DataError: The required JWK member \"p\" was missing",
            outcome({{"p", std::nullopt},
                     {"q", std::nullopt},
                     {"dp", std::nullopt},
                     {"dq", std::nullopt},
                     {"qi", std::nullopt}}));
  EXPECT_EQ("DataError: The JWK \"e\" member contained a leading zero.",
            outcome({{"e", "AAEAAQ"}}));
  constexpr std::string_view kNotDecoded =
      "\" could not be base64url decoded or contained padding";
  EXPECT_EQ(base::StrCat({"DataError: The JWK member \"d", kNotDecoded}),
            outcome({{"d", of("d") + "=="}}));
  EXPECT_EQ(base::StrCat({"DataError: The JWK member \"n", kNotDecoded}),
            outcome({{"n", replaced(of("n"), '_', '/')}}));
  EXPECT_EQ(base::StrCat({"DataError: The JWK member \"dq", kNotDecoded}),
            outcome({{"dq", replaced(of("dq"), '-', '+')}}));
}

TEST(WebCryptoRsaSsaTest, RefusesBadSpkiAndPkcs8) {
  const std::string trailing = "00000000";
  for (const std::string& spki :
       {std::string(), std::string("618333c4cb"),
        // A key of P-256.
        std::string(
            "3059301306072a8648ce3d020106082a8648ce3d030107034200049cb0cf69303d"
            "afc761d4e4687b4ecf039e6d34ab964af80810d8d558a4a8d6f72d51233a178892"
            "0a86ee08a1962c79efa317fb7879e297dad2146db995fa1c78"),
        std::string(kPublicKeySpki) + trailing}) {
    SCOPED_TRACE(spki);
    EXPECT_EQ("DataError",
              ImportKeyStatus(kWebCryptoKeyFormatSpki, HexStringToBytes(spki),
                              Ssa(), true, kVerify));
  }
  for (const std::string& pkcs8 :
       {std::string(), std::string("618333c4cb"),
        // The primes and what comes of them are zero.
        std::string(
            "30820138020100300d06092a864886f70d0101010500048201223082011e020100"
            "02818100a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f"
            "7ad991d8c51056ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0"
            "b1dfd5cd9508096d5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19"
            "f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137"
            "020301000102818033a5042a90b27d4f5451ca9bbbd0b44771a101af884340aef9"
            "885f2a4bbe92e894a724ac3c568c8f97853ad07c0266c8c6a3ca0929f1e8f11231"
            "884429fc4d9ae55fee896a10ce707c3ed7e734e44727a39574501a532683109c2a"
            "bacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6dcee883547"
            "c6a3b325020100020100020100020100020100"),
        std::string(kEcPrivateKeys[0].pkcs8),
        std::string(kPrivateKeyPkcs8) + trailing}) {
    SCOPED_TRACE(pkcs8);
    EXPECT_EQ("DataError",
              ImportKeyStatus(kWebCryptoKeyFormatPkcs8, HexStringToBytes(pkcs8),
                              Ssa(), true, kSign));
  }
  // A byte of each field in turn.
  for (const auto& [position, name] :
       {std::pair(50, "n"), std::pair(168, "e"), std::pair(175, "d"),
        std::pair(333, "p"), std::pair(373, "q"), std::pair(450, "dp"),
        std::pair(550, "dq"), std::pair(600, "qi")}) {
    SCOPED_TRACE(name);
    std::vector<uint8_t> pkcs8 = HexStringToBytes(kPrivateKeyPkcs8);
    pkcs8[position] ^= 0xFF;
    EXPECT_EQ("DataError", ImportKeyStatus(kWebCryptoKeyFormatPkcs8, pkcs8,
                                           Ssa(), true, kSign));
  }
}

TEST(WebCryptoRsaPssTest, SignsWithARandomSalt) {
  const WebCryptoAlgorithm algorithm = CreateRsaHashedImportAlgorithm(
      kWebCryptoAlgorithmIdRsaPss, kWebCryptoAlgorithmIdSha1);
  const WebCryptoKey public_key = PublicKey(algorithm, kVerify);
  const WebCryptoKey private_key = PrivateKey(algorithm, kSign);
  for (const std::string_view message : {kPublicKeySpki, std::string_view()}) {
    for (const unsigned salt_length : {20u, 0u}) {
      SCOPED_TRACE(base::NumberToString(salt_length));
      const std::string first = SignHex(Pss(salt_length), private_key, message);
      const std::string second =
          SignHex(Pss(salt_length), private_key, message);
      // Without a salt nothing is random.
      EXPECT_EQ(salt_length == 0, first == second);
      for (const std::string& signature : {first, second}) {
        EXPECT_EQ("true",
                  VerifyHex(Pss(salt_length), public_key, signature, message));
        EXPECT_EQ("false", VerifyHex(Pss(salt_length), public_key,
                                     CorruptedHex(signature), message));
        EXPECT_EQ("false", VerifyHex(Pss(salt_length + 1), public_key,
                                     signature, message));
      }
    }
  }
}

TEST(WebCryptoRsaPssTest, VerifiesKnownAnswers) {
  for (const RsaPssKnownAnswer& test_case : kRsaPssKnownAnswers) {
    SCOPED_TRACE(test_case.signature);
    const WebCryptoKey key =
        ImportKeyOf(kWebCryptoKeyFormatSpki, test_case.key,
                    CreateRsaHashedImportAlgorithm(kWebCryptoAlgorithmIdRsaPss,
                                                   test_case.hash),
                    kVerify);
    const WebCryptoAlgorithm algorithm = Pss(test_case.salt_length);
    EXPECT_EQ("true", VerifyHex(algorithm, key, test_case.signature,
                                test_case.message));
    EXPECT_EQ("false", VerifyHex(algorithm, key, test_case.signature,
                                 CorruptedHex(test_case.message)));
    EXPECT_EQ("false",
              VerifyHex(algorithm, key, CorruptedHex(test_case.signature),
                        test_case.message));
  }
}

TEST(WebCryptoRsaOaepTest, ImportsAndExportsPublicJwks) {
  constexpr std::pair<WebCryptoAlgorithmId, std::string_view> kHashes[] = {
      {kWebCryptoAlgorithmIdSha1, "RSA-OAEP"},
      {kWebCryptoAlgorithmIdSha256, "RSA-OAEP-256"},
      {kWebCryptoAlgorithmIdSha384, "RSA-OAEP-384"},
      {kWebCryptoAlgorithmIdSha512, "RSA-OAEP-512"},
  };
  for (const auto& [hash, alg] : kHashes) {
    SCOPED_TRACE(alg);
    const std::string jwk = PublicJwk(alg, R"("encrypt")");
    const WebCryptoKey key =
        ImportKeyOf(kWebCryptoKeyFormatJwk, jwk, ImportOaep(hash), kEncrypt);
    EXPECT_EQ(kWebCryptoKeyTypePublic, key.GetType());
    EXPECT_EQ(jwk, ExportKeyAs(kWebCryptoKeyFormatJwk, key));
    EXPECT_EQ(kPublicKeySpki, ExportKeyAs(kWebCryptoKeyFormatSpki, key));
  }
  const std::string jwk = PublicJwk("RSA-OAEP", R"("encrypt")");
  EXPECT_EQ("Success", ImportChangedJwk(jwk, {{"alg", std::nullopt}},
                                        ImportOaep(), kEncrypt));
  EXPECT_EQ(
      "DataError: The JWK \"alg\" member was inconsistent with that specified "
      "by the Web Crypto call",
      ImportChangedJwk(jwk, {{"alg", "RSA-OAEP-512"}}, ImportOaep(), kEncrypt));
  EXPECT_EQ("DataError: The JWK \"kty\" member was not \"RSA\"",
            ImportChangedJwk(jwk, {{"kty", "oct"}}, ImportOaep(), kEncrypt));
}

TEST(WebCryptoRsaOaepTest, EncryptsAndDecrypts) {
  for (const RsaOaepKnownAnswer& test_case : kRsaOaepKnownAnswers) {
    SCOPED_TRACE(test_case.ciphertext);
    const WebCryptoKey public_key =
        ImportKeyOf(kWebCryptoKeyFormatSpki, test_case.pubkey,
                    ImportOaep(test_case.hash), kEncrypt);
    const WebCryptoKey private_key =
        ImportKeyOf(kWebCryptoKeyFormatPkcs8, test_case.privkey,
                    ImportOaep(test_case.hash), kDecrypt);
    const WebCryptoAlgorithm algorithm = Oaep(test_case.label);
    // The answers are in upper case, and the helpers write lower case.
    const std::string plaintext = base::ToLowerASCII(test_case.plaintext);
    const std::string ciphertext = base::ToLowerASCII(test_case.ciphertext);
    EXPECT_EQ(plaintext, DecryptHex(algorithm, private_key, ciphertext));
    const std::string encrypted = EncryptHex(algorithm, public_key, plaintext);
    EXPECT_NE(ciphertext, encrypted);
    EXPECT_EQ(plaintext, DecryptHex(algorithm, private_key, encrypted));
    // Another label.
    EXPECT_EQ("OperationError", DecryptHex(Oaep("00"), private_key, encrypted));
  }
}

TEST(WebCryptoRsaOaepTest, TakesNoMoreThanTheModulusHolds) {
  // The leading octet, the hash twice and an octet of padding.
  constexpr size_t kMaxSize = 1024 / 8 - 2 - 2 * 20;
  const WebCryptoKey public_key = PublicKey(ImportOaep(), kEncrypt);
  const WebCryptoKey private_key = PrivateKey(ImportOaep(), kDecrypt);
  for (const size_t size : {size_t{0}, kMaxSize - 1, kMaxSize}) {
    SCOPED_TRACE(base::NumberToString(size));
    const std::string message(2 * size, '4');
    EXPECT_EQ(message, DecryptHex(Oaep(), private_key,
                                  EncryptHex(Oaep(), public_key, message)));
  }
  EXPECT_EQ("OperationError",
            EncryptHex(Oaep(), public_key, std::string(2 * kMaxSize + 2, '4')));
  EXPECT_EQ("OperationError",
            DecryptHex(Oaep(), private_key, std::string(2 * 1024 / 8, '4')));
  // SHA-512 needs 1,040 bits for any message.
  EXPECT_EQ(
      "OperationError",
      EncryptHex(Oaep(),
                 PublicKey(ImportOaep(kWebCryptoAlgorithmIdSha512), kEncrypt),
                 "41"));
}

TEST(WebCryptoRsaOaepTest, WrapsAndUnwrapsKeys) {
  const RsaPrivateKey* long_key = nullptr;
  for (const RsaPrivateKey& key : kRsaPrivateKeys) {
    if (key.modulus_length_bits == 2048) {
      long_key = &key;
    }
  }
  ASSERT_TRUE(long_key);
  const WebCryptoKey private_key =
      ImportKeyOf(kWebCryptoKeyFormatPkcs8, long_key->pkcs8, ImportOaep(),
                  kDecrypt | kWebCryptoKeyUsageUnwrapKey);
  // Its public half is its JWK without the rest.
  std::optional<base::DictValue> jwk = base::JSONReader::ReadDict(
      ExportKeyAs(kWebCryptoKeyFormatJwk, private_key), base::JSON_PARSE_RFC);
  ASSERT_TRUE(jwk.has_value());
  for (const std::string_view name :
       {"d", "p", "q", "dp", "dq", "qi", "key_ops"}) {
    EXPECT_TRUE(jwk->Remove(name));
  }
  const WebCryptoKey public_key =
      ImportKeyOf(kWebCryptoKeyFormatJwk, base::WriteJson(*jwk).value_or(""),
                  ImportOaep(), kEncrypt | kWebCryptoKeyUsageWrapKey);

  const std::string_view hex = "000102030405060708090a0b0c0d0e0f";
  const WebCryptoAlgorithm aes = CreateAlgorithm(kWebCryptoAlgorithmIdAesCbc);
  const WebCryptoKey key = ImportRawKey(hex, aes, kEncrypt);
  const std::string jwk_of_key = ExportKeyAs(kWebCryptoKeyFormatJwk, key);
  for (const auto& [format, text] :
       {std::pair(kWebCryptoKeyFormatRaw, std::string(hex)),
        std::pair(kWebCryptoKeyFormatJwk,
                  base::HexEncodeLower(base::as_byte_span(jwk_of_key)))}) {
    const std::string wrapped = WrapKeyHex(format, key, public_key, Oaep());
    EXPECT_EQ(text, DecryptHex(Oaep(), private_key, wrapped));
    WebCryptoKey unwrapped;
    ASSERT_EQ("Success", UnwrapKeyStatus(format, wrapped, private_key, Oaep(),
                                         aes, kEncrypt, &unwrapped));
    EXPECT_EQ(hex, ExportRawKey(unwrapped));
  }
}

}  // namespace mitto::webcrypto
