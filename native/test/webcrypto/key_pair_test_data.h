// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Keys of pairs, and what comes of them, as the tests of components/webcrypto
// have them: made for those tests, and nobody's. Of its RSA keys here is one of
// each size.
//
// Upstream: components/webcrypto/algorithms/test_helpers.cc
// Upstream: components/test/data/webcrypto/bad_ec_keys.json
// Upstream: components/test/data/webcrypto/ec_private_keys.json
// Upstream: components/test/data/webcrypto/ecdh.json
// Upstream: components/test/data/webcrypto/rsa_private_keys.json

#ifndef MITTO_TEST_WEBCRYPTO_KEY_PAIR_TEST_DATA_H_
#define MITTO_TEST_WEBCRYPTO_KEY_PAIR_TEST_DATA_H_

#include <string_view>

#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key.h"

namespace mitto::webcrypto {

// An RSA key of 1,024 bits with the exponent 65537.
inline constexpr std::string_view kPublicKeySpki =
    "30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e"
    "701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ff"
    "edb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d"
    "5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35"
    "f29280e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a21370203010001";

inline constexpr std::string_view kPrivateKeyPkcs8 =
    "30820275020100300d06092a864886f70d01010105000482025f3082025b020100"
    "02818100a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f"
    "7ad991d8c51056ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0"
    "b1dfd5cd9508096d5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19"
    "f105acc2d3f0cb35f29280e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137"
    "020301000102818033a5042a90b27d4f5451ca9bbbd0b44771a101af884340aef9"
    "885f2a4bbe92e894a724ac3c568c8f97853ad07c0266c8c6a3ca0929f1e8f11231"
    "884429fc4d9ae55fee896a10ce707c3ed7e734e44727a39574501a532683109c2a"
    "bacaba283c31b4bd2f53c3ee37e352cee34f9e503bd80c0622ad79c6dcee883547"
    "c6a3b325024100e7e8942720a877517273a356053ea2a1bc0c94aa72d55c6e8629"
    "6b2dfc967948c0a72cbccca7eacb35706e09a1df55a1535bd9b3cc34160b3b6dcd"
    "3eda8e6443024100b69dca1cf7d4d7ec81e75b90fcca874abcde123fd2700180aa"
    "90479b6e48de8d67ed24f9f19d85ba275874f542cd20dc723e6963364a1f942545"
    "2b269a6799fd024028fa13938655be1f8a159cbaca5a72ea190c30089e19cd274a"
    "556f36c4f6e19f554b34c077790427bbdd8dd3ede2448328f385d81b30e8e43b2f"
    "ffa02786197902401a8b38f398fa712049898d7fb79ee0a77668791299cdfa09ef"
    "c0e507acb21ed74301ef5bfd48be455eaeb6e1678255827580a8e4e8e14151d151"
    "0a82a3f2e729024027156aba4126d24a81f3a528cbfb27f56886f840a9f6e86e17"
    "a44b94fe9319584b8e22fdde1e5a2e3bd8aa5ba8d8584194eb2190acf832b847f1"
    "3a3d24a79f4d";

inline constexpr std::string_view kPublicKeyModulus =
    "a56e4a0e701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8"
    "c51056ffedb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd"
    "9508096d5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2"
    "d3f0cb35f29280e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a2137";

struct RsaPrivateKey {
  unsigned modulus_length_bits;
  std::string_view jwk;
  std::string_view pkcs8;
};

inline constexpr RsaPrivateKey kRsaPrivateKeys[] = {
    {512,
     R"({"alg":"RS256","d":"ZmJJJ3PBfirgPEOb844fI_1_zXn3A09X9fkk-65xeTNo3J)"
     R"(eigTPpuB54FC_GXUmqiXLVx5gynO6cwl9wjxVKYQ","dp":"DOUuUiDhtjpnCuIjcG)"
     R"(RWhQYok8NeUO5XV1Uwx1-DxtU","dq":"mKOBL1e74J8OuGtW1kc2-s4VEP5Eeiwe_)"
     R"(_TAeBm-roE","e":"AQAB","kty":"RSA","n":"tFJAFt_UiJsHlRavDgOxOnYKTH)"
     R"(kV-cF1aTDtkzNg6WYt9geaPbAvFnR3FVO0BFsl8tzPzMOTkI_kbOfCfAw3FQ","p":)"
     R"("7kMQn01JVhyHM7B85hLUuNBDsXiboMc4Di81qmxX7r0","q":"wb7rEiGxG4CrybV)"
     R"(Yns9voNQM2NPCuCEgWPLA_vCkuzk","qi":"6rrPQ4YaOLNGtG7TrLXUR_FSWpOFSU)"
     R"(veHTHbFQU6iNU"})",
     "30820155020100300d06092a864886f70d01010105000482013f3082013b020100"
     "024100b4524016dfd4889b079516af0e03b13a760a4c7915f9c1756930ed933360"
     "e9662df6079a3db02f1674771553b4045b25f2dccfccc393908fe46ce7c27c0c37"
     "15020301000102406662492773c17e2ae03c439bf38e1f23fd7fcd79f7034f57f5"
     "f924fbae71793368dc97a28133e9b81e78142fc65d49aa8972d5c798329cee9cc2"
     "5f708f154a61022100ee43109f4d49561c8733b07ce612d4b8d043b1789ba0c738"
     "0e2f35aa6c57eebd022100c1beeb1221b11b80abc9b5589ecf6fa0d40cd8d3c2b8"
     "212058f2c0fef0a4bb3902200ce52e5220e1b63a670ae22370645685062893c35e"
     "50ee57575530c75f83c6d502210098a3812f57bbe09f0eb86b56d64736face1510"
     "fe447a2c1efff4c07819beae81022100eabacf43861a38b346b46ed3acb5d447f1"
     "525a9385494bde1d31db15053a88d5"},
    {1024,
     R"({"alg":"RS256","d":"OUtBVkkjypeJak-aSRhlgXCpcukkzy5ZUY6nxJYjRavZ9D)"
     R"(G7T9lW4vYuhdHeTTsvR92j9BQQowCojE4K2EgzTO-w323LRkAWO9PuovFFjg5UFVo3)"
     R"(n27TWGF1GeAlct6BefAVdv7O7dZzYYuFwbxOde72r0dl7VnnUmTqlP2GmSE","dp":)"
     R"("jj-YFfCnRKyofw9b858VnIpQ_HLKgtydb1wgM64-q3UcZtOglu-ODSjIYt8A7ofr2)"
     R"(bL5z6Zk-aqa7C0cnOnoAw","dq":"k8tgu267woHMO_RVh8ECrWLHTa_kiIoY_KYLF)"
     R"(iFznLYD8dnscOrMlpkqIJYIX-DM5BsXcFGrKXhtUSzMJljksQ","e":"AQAB","kty)"
     R"(":"RSA","n":"0fIJ9KufPFnj1BmonFf6_OV1-0GfycSMVHNFzALq_8XS6Z-MI58qC)"
     R"(ya9XrDGi92njnomeJt06j9YizkkbtTWnSpyAxydtqQ9ms2ZKIIucEWUyyrmg3iZP7H)"
     R"(Lw-BxWOgFwYqFlteJ32Vdvo9HTuJCRcFs9FgVVQs6wWhgVbO8b7c","p":"_1zotW3)"
     R"(F2U4pMEdvV4528N-0bRxUYlz4zFKolvN4rGsQSgz4ALr0zmhQBcYeX88K3AaBCB1fQ)"
     R"(2SN5LjhFSyHJw","q":"0ngfluJ5cK5CtM0jN8H6gZt8eoe7BnNeB7RYmnH3epgCZv)"
     R"(9wlnSAgXEwFoTDo44JQA3cEqyse5QCs4T1_8Ws8Q","qi":"aYt1HO6GYnSB35wbAq)"
     R"(EkVb4pb6sfWEV2njJijCzZILN9YFfj5HGAKFLC3K2kVkum0iAIzl16bkfRQcSSe7lc)"
     R"(CQ"})",
     "30820277020100300d06092a864886f70d0101010500048202613082025d020100"
     "02818100d1f209f4ab9f3c59e3d419a89c57fafce575fb419fc9c48c547345cc02"
     "eaffc5d2e99f8c239f2a0b26bd5eb0c68bdda78e7a26789b74ea3f588b39246ed4"
     "d69d2a72031c9db6a43d9acd9928822e704594cb2ae68378993fb1cbc3e07158e8"
     "05c18a8596d789df655dbe8f474ee24245c16cf45815550b3ac1686055b3bc6fb7"
     "0203010001028180394b41564923ca97896a4f9a4918658170a972e924cf2e5951"
     "8ea7c4962345abd9f431bb4fd956e2f62e85d1de4d3b2f47dda3f41410a300a88c"
     "4e0ad848334cefb0df6dcb4640163bd3eea2f1458e0e54155a379f6ed358617519"
     "e02572de8179f01576feceedd673618b85c1bc4e75eef6af4765ed59e75264ea94"
     "fd869921024100ff5ce8b56dc5d94e2930476f578e76f0dfb46d1c54625cf8cc52"
     "a896f378ac6b104a0cf800baf4ce685005c61e5fcf0adc0681081d5f43648de4b8"
     "e1152c8727024100d2781f96e27970ae42b4cd2337c1fa819b7c7a87bb06735e07"
     "b4589a71f77a980266ff709674808171301684c3a38e09400ddc12acac7b9402b3"
     "84f5ffc5acf10241008e3f9815f0a744aca87f0f5bf39f159c8a50fc72ca82dc9d"
     "6f5c2033ae3eab751c66d3a096ef8e0d28c862df00ee87ebd9b2f9cfa664f9aa9a"
     "ec2d1c9ce9e80302410093cb60bb6ebbc281cc3bf45587c102ad62c74dafe4888a"
     "18fca60b1621739cb603f1d9ec70eacc96992a2096085fe0cce41b177051ab2978"
     "6d512ccc2658e4b10240698b751cee86627481df9c1b02a12455be296fab1f5845"
     "769e32628c2cd920b37d6057e3e471802852c2dcada4564ba6d22008ce5d7a6e47"
     "d141c4927bb95c09"},
    {2048,
     R"({"alg":"RS256","d":"EzQzfMlgWee_0LpiwB33L56RIuIWtELvzJHbBOp96VMH3t)"
     R"(hn-Rs0cU0fmmKxxP_TylIXmyzGbJ6uR2IxZr3LUQ6pnyOL8CnW9pHslvzS1bTkuRom)"
     R"(1ZWTFuuZOhJ2S2auH4OPEZNcSi-2k1Ts2bbTGyHi_lAFumBqGvTK20QwA2-dkqAVvJ)"
     R"(EzLc4ZTwhdPxNzQXxuTYEzl9CrJ_IIh95daRcmthtP2ZPxS3UypUdvqfRlmEZHADYd)"
     R"(56jghld4yoU-P3L37i13_p8Ph_AowZSacD-vhAUAhc9cmRQxpqvDvhbG3jh5tFks3P)"
     R"(oVqE3qTMiFmol_pbPmUbaTGtiiFLl7EQ","dp":"xb9-sNA1Pb_bCnT9VBTiMNycGm)"
     R"(Z8qrtLBtLhB5-Rv1T1tILcNh3ipPccmQ4_h5C27wQOY66raWxrDhYlisKcNKatAY5R)"
     R"(gXY1HqugaeLYip7wLlo8qQ1hKTIuw5miT-a-GHOXszDCkMf1ncLtrtbqEWvig9sOV5)"
     R"(pKc93hvFlq5l0","dq":"QVlqWgOfHwqfUwbZpk1a1PQgkfBtEQuDTVGnFLamkXByJ)"
     R"(htkMfnfygCI4YG75QT9rx5kSMAEY1dALV5ccKD1HRD4YNxxusIqSTUDekA-8xtaegk)"
     R"(ykbPvpoBrgCuJ2qhw68LarFXWtqdYUBOgSCveaPoRa3KQ7L0LDaPNJr67sS0","e":)"
     R"("AQAB","kty":"RSA","n":"ydKf-p3Ztcg9bu4-gHCeMnvX_ilyDoSEqN-iWeI68W)"
     R"(yXJfGATvNBYCA4y7ZG7Nptx2zy6lcYhjQCOC2ul13Y3xNSgZuhkY-lX8UD0HAQhk-T)"
     R"(imGJbl1MNnaQaEJa4id48nCWoAnDzJpi-mV86AMnU3VU51QTeZoL9hou90H7YwJPUj)"
     R"(LWx309MXv1C5pQQcrZPkQcQabk6f2cVyKr3xr5Z6EtMpmo788H16CWW2Z6kYRcHMw5)"
     R"(qusWP_iBWbOaLHPBip66psVb0ZEWk6IYMq4A-5Bzd7mrcigqK8V5iL0Jt_lMAK5_CD)"
     R"(6rtR5FrjmoiD3W1JcfWX64IXjXj8PP5isTTQ","p":"5Ad6rDkkcvAVz7tH3f4-mao)"
     R"(0n9NruPBzLTkkN5q2YpE5i45iuL3e4P2xGkXtmCq7AE-NlqOcndTeWIZanQ7nnDJZG)"
     R"(NV712xuZX7LEA8lQe6pcPiLnQ7GdH9YwK4AozTKecl_gzazHiU8FjMqt9ohrQ6H3jA)"
     R"(-EFg47Tfn-ZBhAS8","q":"4pQ3aZXHpAkv_lmc_DiueNk0cQVSm8IxJbDpQHavlGW)"
     R"(SK1w1YUw4SQf5vlJ42H3v90drqNZ9rORWaopwgYyh9DffhTLE6YsbNsmlP5HTdcda8)"
     R"(zzRlb6FkoPVNdz6CyMElJi_-3TQTmr632nVhlOuC8MkBO39_HN_GhHAtHPbfEM","q)"
     R"(i":"adR2A26MJMpFvq7G2L2806JDMkBkf1AR3Sch3GcDlkXE-P_3i2OP-HZTPHz5Ai)"
     R"(tqm7lb4OeUWRB_BXrbAaSAMbWMUj5gWUhYGepu7xNTzWdS4wMa4qevie7zLMG4eCeO)"
     R"(d7HamkTe4_n4e4ADhBOLZZ_uB4hqbNGD27uFC0CvYcQ"})",
     "308204bd020100300d06092a864886f70d0101010500048204a7308204a3020100"
     "0282010100c9d29ffa9dd9b5c83d6eee3e80709e327bd7fe29720e8484a8dfa259"
     "e23af16c9725f1804ef341602038cbb646ecda6dc76cf2ea5718863402382dae97"
     "5dd8df1352819ba1918fa55fc503d07010864f938a61896e5d4c36769068425ae2"
     "2778f27096a009c3cc9a62fa657ce80327537554e75413799a0bf61a2ef741fb63"
     "024f5232d6c77d3d317bf50b9a5041cad93e441c41a6e4e9fd9c5722abdf1af967"
     "a12d3299a8efcf07d7a0965b667a91845c1ccc39aaeb163ff88159b39a2c73c18a"
     "9ebaa6c55bd1911693a21832ae00fb907377b9ab72282a2bc57988bd09b7f94c00"
     "ae7f083eabb51e45ae39a8883dd6d4971f597eb82178d78fc3cfe62b134d020301"
     "0001028201001334337cc96059e7bfd0ba62c01df72f9e9122e216b442efcc91db"
     "04ea7de95307ded867f91b34714d1f9a62b1c4ffd3ca52179b2cc66c9eae476231"
     "66bdcb510ea99f238bf029d6f691ec96fcd2d5b4e4b91a26d5959316eb993a1276"
     "4b66ae1f838f11935c4a2fb69354ecd9b6d31b21e2fe5005ba606a1af4cadb4430"
     "036f9d92a015bc91332dce194f085d3f1373417c6e4d813397d0ab27f20887de5d"
     "691726b61b4fd993f14b7532a5476fa9f46598464700361de7a8e0865778ca853e"
     "3f72f7ee2d77fe9f0f87f028c1949a703faf84050085cf5c991431a6abc3be16c6"
     "de3879b4592cdcfa15a84dea4cc8859a897fa5b3e651b6931ad8a214b97b110281"
     "8100e4077aac392472f015cfbb47ddfe3e99aa349fd36bb8f0732d3924379ab662"
     "91398b8e62b8bddee0fdb11a45ed982abb004f8d96a39c9dd4de58865a9d0ee79c"
     "325918d57bd76c6e657ecb100f2541eea970f88b9d0ec6747f58c0ae00a334ca79"
     "c97f8336b31e253c16332ab7da21ad0e87de303e105838ed37e7f99061012f0281"
     "8100e294376995c7a4092ffe599cfc38ae78d9347105529bc23125b0e94076af94"
     "65922b5c35614c384907f9be5278d87deff7476ba8d67dace4566a8a70818ca1f4"
     "37df8532c4e98b1b36c9a53f91d375c75af33cd195be859283d535dcfa0b230494"
     "98bffb74d04e6afadf69d58653ae0bc32404edfdfc737f1a11c0b473db7c430281"
     "8100c5bf7eb0d0353dbfdb0a74fd5414e230dc9c1a667caabb4b06d2e1079f91bf"
     "54f5b482dc361de2a4f71c990e3f8790b6ef040e63aeab696c6b0e16258ac29c34"
     "a6ad018e518176351eaba069e2d88a9ef02e5a3ca90d6129322ec399a24fe6be18"
     "7397b330c290c7f59dc2edaed6ea116be283db0e579a4a73dde1bc596ae65d0281"
     "8041596a5a039f1f0a9f5306d9a64d5ad4f42091f06d110b834d51a714b6a69170"
     "72261b6431f9dfca0088e181bbe504fdaf1e6448c0046357402d5e5c70a0f51d10"
     "f860dc71bac22a4935037a403ef31b5a7a093291b3efa6806b802b89daa870ebc2"
     "daac55d6b6a7585013a0482bde68fa116b7290ecbd0b0da3cd26bebbb12d028180"
     "69d476036e8c24ca45beaec6d8bdbcd3a2433240647f5011dd2721dc67039645c4"
     "f8fff78b638ff876533c7cf9022b6a9bb95be0e79459107f057adb01a48031b58c"
     "523e6059485819ea6eef1353cd6752e3031ae2a7af89eef32cc1b878278e77b1da"
     "9a44dee3f9f87b800384138b659fee07886a6cd183dbbb850b40af61c4"},
    {4096,
     R"({"alg":"RS256","d":"gAG_X6SlTdTzsfsyyew9UDxKjgdlgKUnKcoeku3r0Bh3lr)"
     R"(j0UgC_bh84dyzS3N7Xl6FrcTH_L69ySilcic2jk6OProt4E4XFc6x5SGhUQEekKHzj)"
     R"(I1nTlr8wVRtJ3eesDBRshK0rSjOrwTqWaBnk5sBG4ZLii8DzuxiLBLza42jWXRrtTZ)"
     R"(ejeBNPk19dRODmvh-avl91CYft3zSjZDweBnrfW2FkeQeyVf5hY_irzR_GDXWGOjq3)"
     R"(eTvwQJqQLxI1M7Wc62SxBkZejMROLfOmdIdcp3QFRZKxemlXk8kYFtQfeotngPzPLt)"
     R"(vO2rE3DtO3TrBsiaM7pEbgx4oZuCXJfLhKPVxLD3QbDlt3OKPYLheSs2jRzjsk4jDY)"
     R"(WnzeG3UWMlS3O8jH0MWy6ZeJu6rFzuDHBWdFNTUyr7FUZnEoxH8YztIvehgQs1_Cqb)"
     R"(4e_FBAj7II8x9VSc7BOcIASMBA0hQqre0f6j-k_SIv1seOheaAQMxmwnR-gvKT2uCP)"
     R"(TsCG4ENyEECfSpgvrrcKDtovDdeMecGumw3REdTJaW7yk2SjaGXOWwI_GGz6WWdBgZ)"
     R"(IdcuNkcOn_VcivcjebZLY4_WTKbGWEnlQsEL8VM5vzlJs2R_t17ReazM0UkrNvglsZ)"
     R"(61Hc4_4w48p4wUyro4m3Wtbgxdtx4BlPhsLDNrwGWcE","dp":"VFEtUYQZ7IR3PeO)"
     R"(lx1i2Wictdw8HtvlraYQNetxtPc8hGAUk5sHeA2-Gj0chVLCl8t3eCKYcKkU0eyMUA)"
     R"(OjG1Fhza10qwQz0izHBNVvuy_c8YyHB3HB8Ks4NjSY8E9i4O1OMipafyLgbfmq9-xH)"
     R"(fKpSx7XnBtQn5_6ofdltGkK0tCm3eYIw8WKeD5B4hhELRbwcRWYebQBmq-eeSdls4k)"
     R"(I-Q-ALpeoNrTM-eKSs8N4rKCL8ZnUmHH7TuYz5_Oarl2q8tYZ9hAqI7fnHDywDq0L-)"
     R"(8ka305_xU36MwkwKaEDddt9ch4GFI7qNJS8TMG3m7_CoEXz7RA6-t4SrrUaJ6rw",")"
     R"(dq":"TFw0GnI2BywizrGq4z4bng7bRE0jVaL9B0SPQERnLBn-4b9pM6c9dXSoNilt2)"
     R"(cRPWJlD9jRyWLzNoWcsY_czvAC4PiRM5ad1BR_FYj5VaH08gJNVGnxe2LgGsWZYt2t)"
     R"(7wO7Q5GZvXB-fZVMdSyhb4nJVVjGSG4ozTQPT442FAlxPUkgIg7K5trscN0yuF4j0D)"
     R"(CRERtqNqOiM0KR-qhE3J261JkztA7TvK49LbOFj_uGqenOiiEPYZz4LWC7F2r2VpRy)"
     R"(7hvW07DPVL7pLVUc0LJjZbGhgN1Dm27s9VPS0enCg-XkPLNKbg85fKiW2fTJWjNM_o)"
     R"(eKjqnBUau4B__L04Q","e":"AQAB","kty":"RSA","n":"ttSkDrqmkwBTl55p3Yb)"
     R"(IZSXnV4Uk6AqISwkoTd2Xg3PIXCu8PaUDBe8tMBgRmFCtZFX1ZywgtAsOycYuco1qz)"
     R"(yCViIua94Njop2Sdq2G4TU-kjDtXICa4X3sFYLahS7qOR9DbiuHSSGoqzRE6BKYak0)"
     R"(DQ1KOOkbz9HEF-4CjAJtKCnCzkBCcCVgIHazc5ERU3WT1t6w-BgUNKAtlX2rv87sYr)"
     R"(ZVKxMzodbO6uEqUvUmczFQ4qR71Boeo_YhxYLSzFF_DqU8K2IBv3lzGkF2TdsM-cOS)"
     R"(BHFvT6I-Ys9TWwLd6Z7AplAARYgDp01scqRBub66mxdMjtaHzy4yyY73XGmCqpqtAH)"
     R"(bJId5a22eMcuHO4jB8Rf1lwvvo2UJpPvgTF_joiws4ya3z7I-VcP0RFR83T2MAIfqo)"
     R"(0-NFdqCWUWQ8GoUBev5YchIaW0FtGq2hwqH7suLyxblqnFnPULUMY8adPBdBjjyN8C)"
     R"(aQTKkqhXo70-d5HxMR8_C4gyMDZrX_ukk4uPNsAu-TzA8St1CEnUU1WLg8_v8qZ84i)"
     R"(y8XR0YXC3NrLVJ9FyMz3_7pCI-0BXbON6n6UHNFU37bb2SY61pybNKjUVA4PhopKHa)"
     R"(o8FsJtPnbYA-7BKebQEcxGnwaiStuyj00tezVcW4Q2VW2OQOcMahTqJx3Uu_EHnLfh)"
     R"(Xdi8","p":"87idSnrcp6zZwvLR16yZ_vS3TNcxIIT9RFDJayOOcCsqDJp4hMSP0QB)"
     R"(2fxZrYAG--y07AEithhh8vxVRpRJG8UedrRu-RDd6rZFrvVnd1Rg-5RKbgFkpCN2rD)"
     R"(3R1IiQ-sB0son14KYytL8wceUNl_xKUUex1GKUEkZwQq75ut_jWnTnDK0M5poGalJb)"
     R"(dn5n-dnKnFyVe3-kATM6shm03coxdKxLch1IvT824lQ508B_-af1ic0VjOkX1uioB9)"
     R"(2uWED-ASSD88Lb7l8aqy7g1w4gmZ79PNJiSvKw2T9FbnOGpEr3GenPK113FTIUYskh)"
     R"(S5aiAR5NWtX-vQbBEynHWzw","q":"wAqxYtJBQ4BZOnxxzv0cQ88XFm6N3ToJPKiG)"
     R"(C32SqlZrm6l2C01Bhaymrf8nv8_97R_iSZWxDCTNxcqsjreQ00vLIu3dk6VzROIDQv)"
     R"(xzPfIeaa74OkAVlXqG-WYUtNbwHnCeeIg8JayhRx60pNJCsTl_NuALwp-gWOCzQn3t)"
     R"(gqQOK_wjIKMhF1wCf9E2ebVQnZPsB35yrbAcEZPzSx8z5-QREGqaEGK9CRx9Mm8Twi)"
     R"(pQnaKBk2QfHO-H-WtOcFINfDTv71nRgzmISDhNF-0nBzsIIv2Zaoz-Z6mPerrYIt2t)"
     R"(8716q12EQ0DHO6Y3VkB2MUZGSoG_yD1eRbbcVEJCoQ","qi":"U2phYaBgtocwlnmi)"
     R"(piS7UZ7WMi-Vr40B5qQjmnF8JaZ36kuPEqqWGWUAN6U9YF2PzffWNVXPKa2AOI7Urk)"
     R"(BI5h5gtD9dkyOKgoidYblcv5b2lyI6kFe_D9ahKiJ89ghQwC04o8mY_ZfvTBI_K7ju)"
     R"(qIJy01Lln9vF24MBu3NUNWMbEpj3gO1mjsRjJZThFI5ocUSXG9F8d2NIxoTnWrxrih)"
     R"(gF6Zwq4O3vJnPYPftABm-ROZ-l-oQbD3LyWLbBqQ33PGkvcksDzk1JjDMdv-UlxO_r)"
     R"(b8hxHFq1L-qo1aiNiXyo6NarUkJKJbDbKNgNJJEbPDn5zCqyy-plNN0052LLoA"})",
     "30820942020100300d06092a864886f70d01010105000482092c30820928020100"
     "0282020100b6d4a40ebaa6930053979e69dd86c86525e7578524e80a884b09284d"
     "dd978373c85c2bbc3da50305ef2d3018119850ad6455f5672c20b40b0ec9c62e72"
     "8d6acf2095888b9af78363a29d9276ad86e1353e9230ed5c809ae17dec1582da85"
     "2eea391f436e2b874921a8ab3444e812986a4d0343528e3a46f3f47105fb80a300"
     "9b4a0a70b390109c0958081dacdce44454dd64f5b7ac3e06050d280b655f6aeff3"
     "bb18ad954ac4cce875b3bab84a94bd499ccc5438a91ef50687a8fd887160b4b314"
     "5fc3a94f0ad8806fde5cc6905d9376c33e70e4811c5bd3e88f98b3d4d6c0b77a67"
     "b0299400116200e9d35b1ca9106e6faea6c5d323b5a1f3cb8cb263bdd71a60aaa6"
     "ab401db2487796b6d9e31cb873b88c1f117f5970befa36509a4fbe04c5fe3a22c2"
     "ce326b7cfb23e55c3f444547cdd3d8c0087eaa34f8d15da82594590f06a1405ebf"
     "961c848696d05b46ab6870a87eecb8bcb16e5aa71673d42d4318f1a74f05d0638f"
     "237c09a4132a4aa15e8ef4f9de47c4c47cfc2e20c8c0d9ad7fee924e2e3cdb00bb"
     "e4f303c4add42127514d562e0f3fbfca99f388b2f174746170b736b2d527d17233"
     "3dffee9088fb40576ce37a9fa507345537edb6f6498eb5a726cd2a35150383e1a2"
     "92876a8f05b09b4f9db600fbb04a79b4047311a7c1a892b6eca3d34b5ecd5716e1"
     "0d955b639039c31a853a89c7752efc41e72df857762f0203010001028202010080"
     "01bf5fa4a54dd4f3b1fb32c9ec3d503c4a8e076580a52729ca1e92edebd0187796"
     "b8f45200bf6e1f38772cd2dcded797a16b7131ff2faf724a295c89cda393a38fae"
     "8b781385c573ac794868544047a4287ce32359d396bf30551b49dde7ac0c146c84"
     "ad2b4a33abc13a966819e4e6c046e192e28bc0f3bb188b04bcdae368d65d1aed4d"
     "97a378134f935f5d44e0e6be1f9abe5f750987eddf34a3643c1e067adf5b616479"
     "07b255fe6163f8abcd1fc60d75863a3ab7793bf0409a902f123533b59ceb64b106"
     "465e8cc44e2df3a674875ca774054592b17a695793c91816d41f7a8b6780fccf2e"
     "dbcedab1370ed3b74eb06c89a33ba446e0c78a19b825c97cb84a3d5c4b0f741b0e"
     "5b7738a3d82e1792b368d1ce3b24e230d85a7cde1b75163254b73bc8c7d0c5b2e9"
     "9789bbaac5cee0c7056745353532afb154667128c47f18ced22f7a1810b35fc2a9"
     "be1efc50408fb208f31f5549cec139c20048c040d2142aaded1fea3fa4fd222fd6"
     "c78e85e68040cc66c2747e82f293dae08f4ec086e0437210409f4a982faeb70a0e"
     "da2f0dd78c79c1ae9b0dd111d4c9696ef29364a36865ce5b023f186cfa59674181"
     "921d72e36470e9ff55c8af72379b64b638fd64ca6c65849e542c10bf15339bf394"
     "9b3647fb75ed179acccd1492b36f825b19eb51dce3fe30e3ca78c14caba389b75a"
     "d6e0c5db71e0194f86c2c336bc0659c10282010100f3b89d4a7adca7acd9c2f2d1"
     "d7ac99fef4b74cd7312084fd4450c96b238e702b2a0c9a7884c48fd100767f166b"
     "6001befb2d3b0048ad86187cbf1551a51246f1479dad1bbe44377aad916bbd59dd"
     "d5183ee5129b80592908ddab0f747522243eb01d2ca27d78298cad2fcc1c794365"
     "ff129451ec7518a504919c10abbe6eb7f8d69d39c32b4339a6819a9496dd9f99fe"
     "7672a717255edfe9004cceac866d37728c5d2b12dc87522f4fcdb8950e74f01ffe"
     "69fd627345633a45f5ba2a01f76b96103f804920fcf0b6fb97c6aacbb835c38826"
     "67bf4f349892bcac364fd15b9ce1a912bdc67a73cad75dc54c8518b24852e5a880"
     "479356b57faf41b044ca71d6cf0282010100c00ab162d2414380593a7c71cefd1c"
     "43cf17166e8ddd3a093ca8860b7d92aa566b9ba9760b4d4185aca6adff27bfcffd"
     "ed1fe24995b10c24cdc5caac8eb790d34bcb22eddd93a57344e20342fc733df21e"
     "69aef83a4015957a86f96614b4d6f01e709e78883c25aca1471eb4a4d242b1397f"
     "36e00bc29fa058e0b3427ded82a40e2bfc2320a321175c027fd13679b5509d93ec"
     "077e72adb01c1193f34b1f33e7e411106a9a1062bd091c7d326f13c22a509da281"
     "93641f1cef87f96b4e70520d7c34efef59d183398848384d17ed27073b0822fd99"
     "6a8cfe67a98f7abad822ddadf3bd7aab5d844340c73ba6375640763146464a81bf"
     "c83d5e45b6dc544242a10282010054512d518419ec84773de3a5c758b65a272d77"
     "0f07b6f96b69840d7adc6d3dcf21180524e6c1de036f868f472154b0a5f2ddde08"
     "a61c2a45347b231400e8c6d458736b5d2ac10cf48b31c1355beecbf73c6321c1dc"
     "707c2ace0d8d263c13d8b83b538c8a969fc8b81b7e6abdfb11df2a94b1ed79c1b5"
     "09f9ffaa1f765b4690ad2d0a6dde608c3c58a783e41e218442d16f071159879b40"
     "19aaf9e792765b38908f90f802e97a836b4ccf9e292b3c378aca08bf199d49871f"
     "b4ee633e7f39aae5daaf2d619f6102a23b7e71c3cb00ead0bfbc91adf4e7fc54df"
     "a33093029a10375db7d721e06148eea3494bc4cc1b79bbfc2a045f3ed103afade1"
     "2aeb51a27aaf028201004c5c341a7236072c22ceb1aae33e1b9e0edb444d2355a2"
     "fd07448f4044672c19fee1bf6933a73d7574a836296dd9c44f589943f6347258bc"
     "cda1672c63f733bc00b83e244ce5a775051fc5623e55687d3c8093551a7c5ed8b8"
     "06b16658b76b7bc0eed0e4666f5c1f9f65531d4b285be272555631921b8a334d03"
     "d3e38d85025c4f52480883b2b9b6bb1c374cae1788f40c244446da8da8e88cd0a4"
     "7eaa1137276eb5264ced03b4ef2b8f4b6ce163fee1aa7a73a28843d8673e0b582e"
     "c5dabd95a51cbb86f5b4ec33d52fba4b5547342c98d96c68603750e6dbbb3d54f4"
     "b47a70a0f9790f2cd29b83ce5f2a25b67d32568cd33fa1e2a3aa70546aee01fff2"
     "f4e102820100536a6161a060b687309679a2a624bb519ed6322f95af8d01e6a423"
     "9a717c25a677ea4b8f12aa9619650037a53d605d8fcdf7d63555cf29ad80388ed4"
     "ae4048e61e60b43f5d93238a82889d61b95cbf96f697223a9057bf0fd6a12a227c"
     "f60850c02d38a3c998fd97ef4c123f2bb8eea88272d352e59fdbc5db8301bb7354"
     "35631b1298f780ed668ec4632594e1148e687144971bd17c776348c684e75abc6b"
     "8a1805e99c2ae0edef2673d83dfb40066f91399fa5fa841b0f72f258b6c1a90df7"
     "3c692f724b03ce4d498c331dbfe525c4efeb6fc8711c5ab52feaa8d5a88d897ca8"
     "e8d6ab52424a25b0db28d80d24911b3c39f9cc2ab2cbea6534dd34e762cba0"},
};

struct EcPrivateKey {
  WebCryptoNamedCurve curve;
  std::string_view jwk;
  // What comes in, and what goes out, which always has the public key.
  std::string_view pkcs8;
  std::string_view exported_pkcs8;
};

inline constexpr EcPrivateKey kEcPrivateKeys[] = {
    {kWebCryptoNamedCurveP256,
     R"({"kty":"EC","crv":"P-256","d":"H-M5UMX0YRJK6ZLCvf3xxzsWFfVxvVZ-YNG)"
     R"(aofSM30I","x":"fBEMZtz9qAf25p5F3bPHT2mhSE0gPo3Frajpqd18s8c","y":"D)"
     R"(fRImG5RveXRV2-ZkB-cLGqAakf9kHZDpyuDVZfvyMY"})",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "0104201fe33950c5f461124ae992c2bdfdf1c73b1615f571bd567e60d19aa1f48c"
     "df42a144034200047c110c66dcfda807f6e69e45ddb3c74f69a1484d203e8dc5ad"
     "a8e9a9dd7cb3c70df448986e51bde5d1576f99901f9c2c6a806a47fd907643a72b"
     "835597efc8c6",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "0104201fe33950c5f461124ae992c2bdfdf1c73b1615f571bd567e60d19aa1f48c"
     "df42a144034200047c110c66dcfda807f6e69e45ddb3c74f69a1484d203e8dc5ad"
     "a8e9a9dd7cb3c70df448986e51bde5d1576f99901f9c2c6a806a47fd907643a72b"
     "835597efc8c6"},
    {kWebCryptoNamedCurveP384,
     R"({"kty":"EC","crv":"P-384","d":"pJLOj6kAhMIn4aMveXTTnp_2en6HBew0GbN)"
     R"(ftgdYK-vUYeCxUgrHbsLdTptj665x","x":"5V_ubEnY1SP1znv5wEJc5P9lBwi33l)"
     R"(z7CVkBUjl5p_BCYC2zCFRzU2mBO1w_Xvho","y":"KPWcxdxQmJKpiNOKjiUZ3j0MT)"
     R"(9D72wmT448YUGwXYGxeJCSSRvHOlJg6U2HFvpg-"})",
     "3081b6020100301006072a8648ce3d020106052b8104002204819e30819b020101"
     "0430a492ce8fa90084c227e1a32f7974d39e9ff67a7e8705ec3419b35fb607582b"
     "ebd461e0b1520ac76ec2dd4e9b63ebae71a16403620004e55fee6c49d8d523f5ce"
     "7bf9c0425ce4ff650708b7de5cfb095901523979a7f042602db30854735369813b"
     "5c3f5ef86828f59cc5dc509892a988d38a8e2519de3d0c4fd0fbdb0993e38f1850"
     "6c17606c5e24249246f1ce94983a5361c5be983e",
     "3081b6020100301006072a8648ce3d020106052b8104002204819e30819b020101"
     "0430a492ce8fa90084c227e1a32f7974d39e9ff67a7e8705ec3419b35fb607582b"
     "ebd461e0b1520ac76ec2dd4e9b63ebae71a16403620004e55fee6c49d8d523f5ce"
     "7bf9c0425ce4ff650708b7de5cfb095901523979a7f042602db30854735369813b"
     "5c3f5ef86828f59cc5dc509892a988d38a8e2519de3d0c4fd0fbdb0993e38f1850"
     "6c17606c5e24249246f1ce94983a5361c5be983e"},
    {kWebCryptoNamedCurveP521,
     R"({"kty":"EC","crv":"P-521","d":"Ab1WvRBhGO2iRhVb1DtCuOE_Cm4l3TuzdgJ)"
     R"(vq03JK2FXvG3-wtFd09DPKjmqaElAQq9IupYBEY2oLG8hCKOiA610","x":"AS-8rv)"
     R"(-mpR8-5NPStRxd7G18cmyjU_wBTqK_fPu5uRDTLL-moA_jm2zbiUbyJ3U5iy4jPAzx)"
     R"(RNeMindCtceju10j","y":"AJze-CPde_mnnozOrNLkUnwjHQrllnrwlY6THX3czyg)"
     R"(Fo-YY3DA5_sn-u9MwUv5MD-6Y8DMQYGSYLYj04DVJ1KZN"})",
     "3081ee020100301006072a8648ce3d020106052b810400230481d63081d3020101"
     "044201bd56bd106118eda246155bd43b42b8e13f0a6e25dd3bb376026fab4dc92b"
     "6157bc6dfec2d15dd3d0cf2a39aa68494042af48ba9601118da82c6f2108a3a203"
     "ad74a181890381860004012fbcaeffa6a51f3ee4d3d2b51c5dec6d7c726ca353fc"
     "014ea2bf7cfbb9b910d32cbfa6a00fe39b6cdb8946f22775398b2e233c0cf144d7"
     "8c8a7742b5c7a3bb5d23009cdef823dd7bf9a79e8cceacd2e4527c231d0ae5967a"
     "f0958e931d7ddccf2805a3e618dc3039fec9febbd33052fe4c0fee98f033106064"
     "982d88f4e03549d4a64d",
     "3081ee020100301006072a8648ce3d020106052b810400230481d63081d3020101"
     "044201bd56bd106118eda246155bd43b42b8e13f0a6e25dd3bb376026fab4dc92b"
     "6157bc6dfec2d15dd3d0cf2a39aa68494042af48ba9601118da82c6f2108a3a203"
     "ad74a181890381860004012fbcaeffa6a51f3ee4d3d2b51c5dec6d7c726ca353fc"
     "014ea2bf7cfbb9b910d32cbfa6a00fe39b6cdb8946f22775398b2e233c0cf144d7"
     "8c8a7742b5c7a3bb5d23009cdef823dd7bf9a79e8cceacd2e4527c231d0ae5967a"
     "f0958e931d7ddccf2805a3e618dc3039fec9febbd33052fe4c0fee98f033106064"
     "982d88f4e03549d4a64d"},
    {kWebCryptoNamedCurveP256,
     R"({"kty":"EC","crv":"P-256","d":"34hZfrnzup5B0cjwNKqSvEjiksO64Q2d9Pn)"
     R"(fjrslyok","x":"ANgNGi1gPKLRDzC2RQJLJ9oeSQtx6yTTbuDEZLHPm9k","y":"l)"
     R"(ZYURbYRHyeqmHQOEKxrVVJZzL0_BByXwMCwRKzAN_k"})",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "010420df88597eb9f3ba9e41d1c8f034aa92bc48e292c3bae10d9df4f9df8ebb25"
     "ca89a1440342000400d80d1a2d603ca2d10f30b645024b27da1e490b71eb24d36e"
     "e0c464b1cf9bd995961445b6111f27aa98740e10ac6b555259ccbd3f041c97c0c0"
     "b044acc037f9",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "010420df88597eb9f3ba9e41d1c8f034aa92bc48e292c3bae10d9df4f9df8ebb25"
     "ca89a1440342000400d80d1a2d603ca2d10f30b645024b27da1e490b71eb24d36e"
     "e0c464b1cf9bd995961445b6111f27aa98740e10ac6b555259ccbd3f041c97c0c0"
     "b044acc037f9"},
    {kWebCryptoNamedCurveP256,
     R"({"kty":"EC","crv":"P-256","d":"Opq2mbDskuslaQOu9IMkLGjIPudm8rfqr8N)"
     R"(AFWwqyHQ","x":"V_S9kHyUTFiXiIJNovS89K0ctDtXe2qthCWjs4J7Bb0","y":"A)"
     R"(HvumiOOQ3XQiRqxlqoB_N3xY5_3ku7PMoKHmSW4dgY"})",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "0104203a9ab699b0ec92eb256903aef483242c68c83ee766f2b7eaafc340156c2a"
     "c874a1440342000457f4bd907c944c589788824da2f4bcf4ad1cb43b577b6aad84"
     "25a3b3827b05bd007bee9a238e4375d0891ab196aa01fcddf1639ff792eecf3282"
     "879925b87606",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "0104203a9ab699b0ec92eb256903aef483242c68c83ee766f2b7eaafc340156c2a"
     "c874a1440342000457f4bd907c944c589788824da2f4bcf4ad1cb43b577b6aad84"
     "25a3b3827b05bd007bee9a238e4375d0891ab196aa01fcddf1639ff792eecf3282"
     "879925b87606"},
    {kWebCryptoNamedCurveP256,
     R"({"kty":"EC","crv":"P-256","d":"AMdmwJND1DN-6tBaXOFsiZgIyPFcfHpMffc)"
     R"(jHITC1bw","x":"t9PMXQhdi3cHs-Vy0iPxbNXid9P7k_sbGxGycoRjzsU","y":"g)"
     R"(KEET8d0MXwkffogoA-3jRQZjTSmNxeUfoxxQ-y53xM"})",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "01042000c766c09343d4337eead05a5ce16c899808c8f15c7c7a4c7df7231c84c2"
     "d5bca14403420004b7d3cc5d085d8b7707b3e572d223f16cd5e277d3fb93fb1b1b"
     "11b2728463cec580a1044fc774317c247dfa20a00fb78d14198d34a63717947e8c"
     "7143ecb9df13",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "01042000c766c09343d4337eead05a5ce16c899808c8f15c7c7a4c7df7231c84c2"
     "d5bca14403420004b7d3cc5d085d8b7707b3e572d223f16cd5e277d3fb93fb1b1b"
     "11b2728463cec580a1044fc774317c247dfa20a00fb78d14198d34a63717947e8c"
     "7143ecb9df13"},
    {kWebCryptoNamedCurveP256,
     R"({"kty":"EC","crv":"P-256","d":"H-M5UMX0YRJK6ZLCvf3xxzsWFfVxvVZ-YNG)"
     R"(aofSM30I","x":"fBEMZtz9qAf25p5F3bPHT2mhSE0gPo3Frajpqd18s8c","y":"D)"
     R"(fRImG5RveXRV2-ZkB-cLGqAakf9kHZDpyuDVZfvyMY"})",
     "3041020100301306072a8648ce3d020106082a8648ce3d03010704273025020101"
     "04201fe33950c5f461124ae992c2bdfdf1c73b1615f571bd567e60d19aa1f48cdf"
     "42",
     "308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201"
     "0104201fe33950c5f461124ae992c2bdfdf1c73b1615f571bd567e60d19aa1f48c"
     "df42a144034200047c110c66dcfda807f6e69e45ddb3c74f69a1484d203e8dc5ad"
     "a8e9a9dd7cb3c70df448986e51bde5d1576f99901f9c2c6a806a47fd907643a72b"
     "835597efc8c6"},
};

struct BadEcKey {
  std::string_view what;
  WebCryptoNamedCurve curve;
  WebCryptoKeyFormat format;
  std::string_view key;
  std::string_view error;
};

inline constexpr BadEcKey kBadEcKeys[] = {
    {"P-521 is requested by importKey(), however the JWK's curve is for "
     "P-256",
     kWebCryptoNamedCurveP521, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","x":"APUKCHAyUMFfBDyMRumXg0NSRc-Y9PJpSw4)"
     R"(vjQKaUU3W8LCG1O2JIADNVZAQeq5pxMCnqV98905XcKB9XbVbzkq0","y":"APLHcL)"
     R"(q4ub5M227NPcJsaY2g0lmc6_PZBPf5yjpV5kcxgQ1zzTFyZOULq6S8KGCFfhbWy7eV)"
     R"(AbyeOjK9Fy6opx3u"})",
     R"(DataError: The JWK's "crv" member specifies a different curve than)"
     R"( requested)"},
    {"P-521 is requested by importKey(), however the JWK's algorithm imp"
     "lies P-256",
     kWebCryptoNamedCurveP521, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","alg":"ES256","crv":"P-521","x":"APUKCHAyUMFfBDyMRumXg)"
     R"(0NSRc-Y9PJpSw4vjQKaUU3W8LCG1O2JIADNVZAQeq5pxMCnqV98905XcKB9XbVbzkq)"
     R"(0","y":"APLHcLq4ub5M227NPcJsaY2g0lmc6_PZBPf5yjpV5kcxgQ1zzTFyZOULq6)"
     R"(S8KGCFfhbWy7eVAbyeOjK9Fy6opx3u"})",
     R"(DataError: The JWK "alg" member was inconsistent with that specifi)"
     R"(ed by the Web Crypto call)"},
    {"crv is missing", kWebCryptoNamedCurveP384, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","x":"hqwS3Qp_5bgf2uhrEkNdMW75OSo_ULMHq2XZxged0NLYGdwJ4)"
     R"(ihhRZwu2Z-6tm-u","y":"rIREB3qu1tbMrL5npMqs7gtaCUo1dcoS6ktHdMAw_hyH)"
     R"(DJJJAj9dxNmtbjM2aMw4"})",
     R"(DataError: The required JWK member "crv" was missing)"},
    {"x is missing", kWebCryptoNamedCurveP384, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-384","y":"rIREB3qu1tbMrL5npMqs7gtaCUo1dcoS6kt)"
     R"(HdMAw_hyHDJJJAj9dxNmtbjM2aMw4"})",
     R"(DataError: The required JWK member "x" was missing)"},
    {"Invalid key (x was corrupted)", kWebCryptoNamedCurveP256,
     kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","x":"nLPPaTA9r8dh1ORoe07PA55tNKuWSvgIENj)"
     R"(VWKSo1vc","y":"LVEjOheIkgqG7gihlix576MX-3h54pfa0hRtuZX6HHg"})",
     "DataError"},
    {"Incorrect kty", kWebCryptoNamedCurveP384, kWebCryptoKeyFormatJwk,
     R"({"kty":"RSA","crv":"P-384","x":"hqwS3Qp_5bgf2uhrEkNdMW75OSo_ULMHq2)"
     R"(XZxged0NLYGdwJ4ihhRZwu2Z-6tm-u","y":"rIREB3qu1tbMrL5npMqs7gtaCUo1d)"
     R"(coS6ktHdMAw_hyHDJJJAj9dxNmtbjM2aMw4"})",
     R"(DataError: The JWK "kty" member was not "EC")"},
    {"SPKI data is empty", kWebCryptoNamedCurveP384, kWebCryptoKeyFormatSpki,
     "", "DataError"},
    {"SPKI data is invalid", kWebCryptoNamedCurveP384, kWebCryptoKeyFormatSpki,
     "00010203", "DataError"},
    {"SPKI data is invalid (1 byte was corrupted)", kWebCryptoNamedCurveP256,
     kWebCryptoKeyFormatSpki,
     "3059301306072a8648ce3d020106082a8748ce3d030107034200049cb0cf69303d"
     "afc761d4e4687b4ecf039e6d34ab964af80810d8d558a4a8d6f72d51233a178892"
     "0a86ee08a1962c79efa317fb7879e297dad2146db995fa1c78",
     "DataError"},
    {"SPKI data is invalid (1 byte truncated from end)",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatSpki,
     "3059301306072a8648ce3d020106082a8648ce3d030107034200049cb0cf69303d"
     "afc761d4e4687b4ecf039e6d34ab964af80810d8d558a4a8d6f72d51233a178892"
     "0a86ee08a1962c79efa317fb7879e297dad2146db995fa1c",
     "DataError"},
    {"Valid SPKI data was provided, however it is for an RSA key",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatSpki,
     "30819f300d06092a864886f70d010101050003818d0030818902818100a56e4a0e"
     "701017589a5187dc7ea841d156f2ec0e36ad52a44dfeb1e61f7ad991d8c51056ff"
     "edb162b4c0f283a12a88a394dff526ab7291cbb307ceabfce0b1dfd5cd9508096d"
     "5b2b8b6df5d671ef6377c0921cb23c270a70e2598e6ff89d19f105acc2d3f0cb35"
     "f29280e1386b6f64c4ef22e1e1f20d0ce8cffb2249bd9a21370203010001",
     "DataError"},
    {"JWK was given where the 'x' member is not zero-padded",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","x":"2A0aLWA8otEPMLZFAksn2h5JC3HrJNNu4MR)"
     R"(ksc-b2Q","y":"lZYURbYRHyeqmHQOEKxrVVJZzL0_BByXwMCwRKzAN_k"})",
     R"(DataError: The JWK's "x" member defines an octet string of length )"
     R"(31 bytes but should be 32)"},
    {"JWK was given where the 'x' member is not zero-padded",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","x":"V_S9kHyUTFiXiIJNovS89K0ctDtXe2qthCW)"
     R"(js4J7Bb0","y":"e-6aI45DddCJGrGWqgH83fFjn_eS7s8ygoeZJbh2Bg"})",
     R"(DataError: The JWK's "y" member defines an octet string of length )"
     R"(31 bytes but should be 32)"},
    {"The SPKI is valid, however contains 3 trailing bytes",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatSpki,
     "3059301306072a8648ce3d020106082a8648ce3d030107034200049cb0cf69303d"
     "afc761d4e4687b4ecf039e6d34ab964af80810d8d558a4a8d6f72d51233a178892"
     "0a86ee08a1962c79efa317fb7879e297dad2146db995fa1c78000000",
     "DataError"},
    {"The 'd' parameter was modified, such that it is no longer consiste"
     "nt with the public key",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","d":"H-M5UMX0YRKK6ZLCvf3xxzsWFfVxvVZ-YNG)"
     R"(aofSM30I","x":"fBEMZtz9qAf25p5F3bPHT2mhSE0gPo3Frajpqd18s8c","y":"D)"
     R"(fRImG5RveXRV2-ZkB-cLGqAakf9kHZDpyuDVZfvyMY"})",
     "DataError: The imported EC key is invalid"},
    {"The 'd' parameter is empty", kWebCryptoNamedCurveP256,
     kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-256","d":"","x":"fBEMZtz9qAf25p5F3bPHT2mhSE0g)"
     R"(Po3Frajpqd18s8c","y":"DfRImG5RveXRV2-ZkB-cLGqAakf9kHZDpyuDVZfvyMY")"
     R"(})",
     R"(DataError: The JWK's "d" member defines an octet string of length )"
     R"(0 bytes but should be 32)"},
    {"The y parameter has been modified (no longer a valid point on curv"
     "e)",
     kWebCryptoNamedCurveP384, kWebCryptoKeyFormatJwk,
     R"({"kty":"EC","crv":"P-384","d":"pJLOj6kAhMIn4aMveXTTnp_2en6HBew0GbN)"
     R"(ftgdYK-vUYeCxUgrHbsLdTptj665x","x":"5V_ubEnY1SP1znv5wEJc5P9lBwi33l)"
     R"(z7CVkBUjl5p_BCYC2zCFRzU2mBO1w_Xvho","y":"KPWcxdxQlJKpiNOKjiUZ3j0MT)"
     R"(9D72wmT448YUGwXYGxeJCSSRvHOlJg6U2HFvpg-"})",
     "DataError"},
    {"The private key is exactly equal to the order, and the public key "
     "is private key * order",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatPkcs8,
     "3066020100301306072a8648ce3d020106082a8648ce3d030107044c304a020101"
     "0420ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc6325"
     "51a12303210000ffffff00000000ffffffffffffffffbce6faada7179e84f3b9ca"
     "c2fc632551",
     "DataError"},
    {"The private key is exactly equal to the order, and the public key "
     "is omitted",
     kWebCryptoNamedCurveP256, kWebCryptoKeyFormatPkcs8,
     "3041020100301306072a8648ce3d020106082a8648ce3d03010704273025020101"
     "0420ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc6325"
     "51",
     "DataError"},
    {"The private key is exactly equal to the order + 11, and the public"
     " key is private key * order",
     kWebCryptoNamedCurveP521, kWebCryptoKeyFormatPkcs8,
     "3081ee020100301006072a8648ce3d020106052b810400230481d63081d3020101"
     "044201ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
     "fffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e9138"
     "6414a181890381860004008a75841259fdedff546f1a39573b4315cfed5dc7ed7c"
     "17849543ef2c54f2991652f3dbc5332663da1bd19b1aebe3191085015c024fa4c9"
     "a902ecc0e02dda0cdb9a0096fb303fcbba2129849d0ca877054fb2293add566210"
     "bd0493ed2e95d4e0b9b82b1bc8a90e8b42a4ab3892331914a95336dcac80e3f481"
     "9b5d58874f92ce48c808",
     "DataError"},
    {"The private key is exactly equal to the order + 11, and the public"
     " key is omitted",
     kWebCryptoNamedCurveP521, kWebCryptoKeyFormatPkcs8,
     "3060020100301006072a8648ce3d020106052b8104002304493047020101044201"
     "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa"
     "51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47aebb6fb71e91386414",
     "DataError"},
};

struct EcdhCase {
  std::string_view what;
  std::string_view public_key;
  std::string_view private_key;
  unsigned length_bits;
  // The bits, or the error.
  std::string_view outcome;
};

inline constexpr EcdhCase kEcdhCases[] = {
    {"256 bits of P-256",
     R"({"crv":"P-256","kty":"EC","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE"})",
     R"({"kty":"EC","crv":"P-256","d":"uN2YSQvxuxhQQ9Y1XXjYi1vr2ZTdzuoDX18)"
     R"(PYu4LU-0","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V6V_KS4_4","y":"0)"
     R"(3j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     256, "163faa3fc4815d47345c8e959f707b2f1d3537e7b2ea1daec23ca8d0a242cff3"},
    {"the same pairs the other way round",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     256, "163faa3fc4815d47345c8e959f707b2f1d3537e7b2ea1daec23ca8d0a242cff3"},
    {"240 bits of them",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     240, "163faa3fc4815d47345c8e959f707b2f1d3537e7b2ea1daec23ca8d0a242"},
    {"no bit of them",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     0, ""},
    {"1 bit, whose byte is 0x16 but for the rest",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     1, "00"},
    {"253 bits, where the last byte loses 3",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     253, "163faa3fc4815d47345c8e959f707b2f1d3537e7b2ea1daec23ca8d0a242cff0"},
    {"521 bits of P-521",
     R"({"crv":"P-521","kty":"EC","x":"ADRllQ0B7icrnJ7ib2r-CXvymGFiC_3f6_o)"
     R"(0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGSQ37P4CRqT_QeivBD","y":"ALKEze)"
     R"(w1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih5iH8jg0GPDKMVoA5ffFmqPwbdgS2B)"
     R"(K18PBFIT7QDGb2Zx"})",
     R"({"crv":"P-521","d":"AI_Zu5xisuK-IIz85dTSoqaQSTxN1I88l05myJJ0ZYFMdQ)"
     R"(2VmjFOIUTonKGG97yOGmikyid-6F48d7iI1zF6VRk7","kty":"EC","x":"ACw6DX)"
     R"(7wqwHVO-JzyOet0B-r10YVLv5R5q_IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb)"
     R"(0gBHGcgUE_I-h-6s","y":"Actm2tCHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4)"
     R"(M-liqA1rLSJN8q-vcSQtZF0JvzwuvGkGuTbvT_DaRQ2pf"})",
     521,
     "0117d54d84379d0fd385be068455a77a5366ab534ff172ab0a121f37d180dccd19"
     "607abb0c41cb9f6f12b01303ac4a69dc2d1d05180181fd496d9769b46bffec3400"},
    {"P-521 the other way round",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"crv":"P-521","kty":"EC","d":"AU3LVJK4dtlbOEFb018ry-D-kYF7J7oQxXL)"
     R"(pXcnQXbTh42FORGGGtySTA83gT_GiHJ0tnvgVrDdUMK1muJBGPrRf","x":"ADRllQ)"
     R"(0B7icrnJ7ib2r-CXvymGFiC_3f6_o0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGS)"
     R"(Q37P4CRqT_QeivBD","y":"ALKEzew1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih)"
     R"(5iH8jg0GPDKMVoA5ffFmqPwbdgS2BK18PBFIT7QDGb2Zx"})",
     521,
     "0117d54d84379d0fd385be068455a77a5366ab534ff172ab0a121f37d180dccd19"
     "607abb0c41cb9f6f12b01303ac4a69dc2d1d05180181fd496d9769b46bffec3400"},
    {"522 bits of it",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"crv":"P-521","kty":"EC","d":"AU3LVJK4dtlbOEFb018ry-D-kYF7J7oQxXL)"
     R"(pXcnQXbTh42FORGGGtySTA83gT_GiHJ0tnvgVrDdUMK1muJBGPrRf","x":"ADRllQ)"
     R"(0B7icrnJ7ib2r-CXvymGFiC_3f6_o0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGS)"
     R"(Q37P4CRqT_QeivBD","y":"ALKEzew1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih)"
     R"(5iH8jg0GPDKMVoA5ffFmqPwbdgS2BK18PBFIT7QDGb2Zx"})",
     522,
     "0117d54d84379d0fd385be068455a77a5366ab534ff172ab0a121f37d180dccd19"
     "607abb0c41cb9f6f12b01303ac4a69dc2d1d05180181fd496d9769b46bffec3400"},
    {"528 bits, the whole bytes of the field",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"crv":"P-521","kty":"EC","d":"AU3LVJK4dtlbOEFb018ry-D-kYF7J7oQxXL)"
     R"(pXcnQXbTh42FORGGGtySTA83gT_GiHJ0tnvgVrDdUMK1muJBGPrRf","x":"ADRllQ)"
     R"(0B7icrnJ7ib2r-CXvymGFiC_3f6_o0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGS)"
     R"(Q37P4CRqT_QeivBD","y":"ALKEzew1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih)"
     R"(5iH8jg0GPDKMVoA5ffFmqPwbdgS2BK18PBFIT7QDGb2Zx"})",
     528,
     "0117d54d84379d0fd385be068455a77a5366ab534ff172ab0a121f37d180dccd19"
     "607abb0c41cb9f6f12b01303ac4a69dc2d1d05180181fd496d9769b46bffec3425"},
    {"7 bits of P-521, which are always zero",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"crv":"P-521","kty":"EC","d":"AU3LVJK4dtlbOEFb018ry-D-kYF7J7oQxXL)"
     R"(pXcnQXbTh42FORGGGtySTA83gT_GiHJ0tnvgVrDdUMK1muJBGPrRf","x":"ADRllQ)"
     R"(0B7icrnJ7ib2r-CXvymGFiC_3f6_o0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGS)"
     R"(Q37P4CRqT_QeivBD","y":"ALKEzew1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih)"
     R"(5iH8jg0GPDKMVoA5ffFmqPwbdgS2BK18PBFIT7QDGb2Zx"})",
     7, "00"},
    {"7 bits of other pairs of P-521",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"kty":"EC","crv":"P-521","d":"Ab1WvRBhGO2iRhVb1DtCuOE_Cm4l3TuzdgJ)"
     R"(vq03JK2FXvG3-wtFd09DPKjmqaElAQq9IupYBEY2oLG8hCKOiA610","x":"AS-8rv)"
     R"(-mpR8-5NPStRxd7G18cmyjU_wBTqK_fPu5uRDTLL-moA_jm2zbiUbyJ3U5iy4jPAzx)"
     R"(RNeMindCtceju10j","y":"AJze-CPde_mnnozOrNLkUnwjHQrllnrwlY6THX3czyg)"
     R"(Fo-YY3DA5_sn-u9MwUv5MD-6Y8DMQYGSYLYj04DVJ1KZN"})",
     7, "00"},
    {"a public key for signatures",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o","use":)"
     R"("sig"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     0, ""},
    {"a public key whose key_ops are no ECDH's",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o","key_o)"
     R"(ps":["encrypt","decrypt"]})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     0, ""},
    {"a bit more than P-256 has",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     257,
     "OperationError: Length specified for ECDH key derivation is too la"
     "rge. Maximum allowed is 256 bits"},
    {"a byte more than P-256 has",
     R"({"kty":"EC","crv":"P-256","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V)"
     R"(6V_KS4_4","y":"03j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     264,
     "OperationError: Length specified for ECDH key derivation is too la"
     "rge. Maximum allowed is 256 bits"},
    {"keys of two curves",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"kty":"EC","crv":"P-256","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE","d":"C)"
     R"(Q8uF_-zB1NftLO6ytwKM3Cnuol64PQw5qOuCzQJeFU"})",
     256,
     "InvalidAccessError: The public parameter for ECDH key derivation i"
     "s for a different named curve"},
    {"a bit more than P-521 has",
     R"({"crv":"P-521","kty":"EC","x":"ACw6DX7wqwHVO-JzyOet0B-r10YVLv5R5q_)"
     R"(IfiWCzclg0u_x57NCtOcFCFpM2ZnS22tyYjZb0gBHGcgUE_I-h-6s","y":"Actm2t)"
     R"(CHBPOKLZMpJV3DaVOluln9zBsE2I0g6iV73I4M-liqA1rLSJN8q-vcSQtZF0Jvzwuv)"
     R"(GkGuTbvT_DaRQ2pf"})",
     R"({"crv":"P-521","kty":"EC","d":"AU3LVJK4dtlbOEFb018ry-D-kYF7J7oQxXL)"
     R"(pXcnQXbTh42FORGGGtySTA83gT_GiHJ0tnvgVrDdUMK1muJBGPrRf","x":"ADRllQ)"
     R"(0B7icrnJ7ib2r-CXvymGFiC_3f6_o0SzLMBIggM8ndQm9l768SToMy1hUo64JsofGS)"
     R"(Q37P4CRqT_QeivBD","y":"ALKEzew1Xe4Sv86lZVqb2xxZ0l7WrE3DPJ93fUtSPih)"
     R"(5iH8jg0GPDKMVoA5ffFmqPwbdgS2BK18PBFIT7QDGb2Zx"})",
     529,
     "OperationError: Length specified for ECDH key derivation is too la"
     "rge. Maximum allowed is 528 bits"},
    {"a private key for encryption",
     R"({"crv":"P-256","kty":"EC","x":"u6dWhaRHrvFF0CiFVuUUFafU6ixveQf9trH)"
     R"(DXJ8hgV8","y":"thSm4LIY35vDD-5LE454eB7TShn919DVVGZ_7tWdjTE"})",
     R"({"kty":"EC","crv":"P-256","d":"uN2YSQvxuxhQQ9Y1XXjYi1vr2ZTdzuoDX18)"
     R"(PYu4LU-0","x":"S2S3tjygMB0DkM-N9jYUgGLt_9_H6km5P9V6V_KS4_4","y":"0)"
     R"(3j8Tyqgrc4R4FAUV2C7-im96yMmfmO_5Om6Kr8YP3o","use":"enc"})",
     256, "163faa3fc4815d47345c8e959f707b2f1d3537e7b2ea1daec23ca8d0a242cff3"},
};

// Two keys of P-521 from different pairs, from which up to 528 bits come.
inline constexpr const EcdhCase& kP521Keys = kEcdhCases[6];

}  // namespace mitto::webcrypto

#endif  // MITTO_TEST_WEBCRYPTO_KEY_PAIR_TEST_DATA_H_
