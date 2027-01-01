// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: components/webcrypto/webcrypto_impl.cc

#include "mitto/webcrypto/webcrypto_impl.h"

#include <limits.h>

#include <memory>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/strings/string_view_util.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "mitto/webcrypto/algorithm_dispatch.h"
#include "mitto/webcrypto/encapsulate_result.h"
#include "mitto/webcrypto/generate_key_result.h"
#include "mitto/webcrypto/status.h"
#include "mitto/webcrypto/web_crypto_algorithm.h"
#include "mitto/webcrypto/web_crypto_key_algorithm.h"
#include "mitto/webcrypto/web_crypto_result.h"

namespace mitto::webcrypto {

namespace {

// ---------------------
// Threading
// ---------------------
//
// WebCrypto operations are generally fast, but a small handful can be slow.
//
// The strategy used here is to run potentially slow WebCrypto operations on a
// thread of their own, one after another, which the requests of dedicated
// workers share.
//
// A few notes to keep in mind:
//
// * PostTaskAndReply() is not used because of how it handles failures -- it
//   leaks the callback when failing to post back to the origin thread.
//
//   This is a problem since WebCrypto may be called from worker threads,
//   which may be aborted at any time. Leaking would be undesirable, and
//   reachable in practice.
//
// * WebCryptoAlgorithm and WebCryptoKey are threadsafe, by virtue of being
//   immutable.
//
// * WebCryptoResult is not threadsafe and should only be operated on the
//   origin thread. HOWEVER, it is safe to delete it from any thread. This can
//   happen if by the time the operation has completed in the crypto thread, the
//   worker thread that initiated the request is gone. Posting back to the
//   origin thread will fail, and the WebCryptoResult will be deleted while
//   running in the crypto thread.
class CryptoThreadPool {
 public:
  CryptoThreadPool() : worker_thread_("WebCrypto") {
    base::Thread::Options options;
    // Nothing waits for an operation when the Page ends.
    options.joinable = false;
    is_started_ = worker_thread_.StartWithOptions(std::move(options));
  }

  CryptoThreadPool(const CryptoThreadPool&) = delete;
  CryptoThreadPool& operator=(const CryptoThreadPool&) = delete;

  static bool PostTask(const base::Location& from_here,
                       base::OnceClosure task) {
    static base::NoDestructor<CryptoThreadPool> crypto_thread_pool;
    // A thread that did not start takes tasks all the same and runs none.
    return crypto_thread_pool->is_started_ &&
           crypto_thread_pool->worker_thread_.task_runner()->PostTask(
               from_here, std::move(task));
  }

 private:
  base::Thread worker_thread_;
  bool is_started_ = false;
};

void CompleteWithThreadPoolError(WebCryptoResult* result) {
  result->CompleteWithError(kWebCryptoErrorTypeOperation,
                            "Failed posting to crypto worker pool");
}

void CompleteWithError(const Status& status, WebCryptoResult* result) {
  DCHECK(status.IsError());

  result->CompleteWithError(status.error_type(), status.error_details());
}

void CompleteWithBufferOrError(const Status& status,
                               const std::vector<uint8_t>& buffer,
                               WebCryptoResult* result) {
  if (status.IsError()) {
    CompleteWithError(status, result);
  } else if (buffer.size() > UINT_MAX) {
    // An ArrayBuffer of Blink's has a smaller range than std::vector<>, so
    // theoretically this could overflow.
    CompleteWithError(Status::ErrorUnexpected(), result);
  } else {
    result->CompleteWithBuffer(buffer);
  }
}

void CompleteWithKeyOrError(const Status& status,
                            const WebCryptoKey& key,
                            WebCryptoResult* result) {
  if (status.IsError()) {
    CompleteWithError(status, result);
  } else {
    result->CompleteWithKey(key);
  }
}

// --------------------------------------------------------------------
// State
// --------------------------------------------------------------------
//
// Ownership of the State object is passed between the crypto thread and the
// origin thread. Under normal completion it is destroyed on the origin thread.
// However it may also be destroyed on the crypto thread if the origin thread
// has vanished (which can happen for worker threads).

struct GenerateKeyState {
  GenerateKeyState(const WebCryptoAlgorithm& algorithm,
                   bool extractable,
                   WebCryptoKeyUsageMask usages,
                   const WebCryptoResult& result,
                   scoped_refptr<base::SingleThreadTaskRunner> task_runner)
      : origin_thread(std::move(task_runner)),
        result(result),
        algorithm(algorithm),
        extractable(extractable),
        usages(usages) {}

  const scoped_refptr<base::SingleThreadTaskRunner> origin_thread;
  Status status;
  WebCryptoResult result;

  const WebCryptoAlgorithm algorithm;
  const bool extractable;
  const WebCryptoKeyUsageMask usages;

  GenerateKeyResult generate_key_result;
};

struct DeriveBitsState {
  DeriveBitsState(const WebCryptoAlgorithm& algorithm,
                  const WebCryptoKey& base_key,
                  std::optional<unsigned int> length_bits,
                  const WebCryptoResult& result,
                  scoped_refptr<base::SingleThreadTaskRunner> task_runner)
      : origin_thread(std::move(task_runner)),
        result(result),
        algorithm(algorithm),
        base_key(base_key),
        length_bits(length_bits) {}

  const scoped_refptr<base::SingleThreadTaskRunner> origin_thread;
  Status status;
  WebCryptoResult result;

  const WebCryptoAlgorithm algorithm;
  const WebCryptoKey base_key;
  const std::optional<unsigned int> length_bits;

  std::vector<uint8_t> derived_bytes;
};

struct DeriveKeyState {
  DeriveKeyState(const WebCryptoAlgorithm& algorithm,
                 const WebCryptoKey& base_key,
                 const WebCryptoAlgorithm& import_algorithm,
                 const WebCryptoAlgorithm& key_length_algorithm,
                 bool extractable,
                 WebCryptoKeyUsageMask usages,
                 const WebCryptoResult& result,
                 scoped_refptr<base::SingleThreadTaskRunner> task_runner)
      : origin_thread(std::move(task_runner)),
        result(result),
        algorithm(algorithm),
        base_key(base_key),
        import_algorithm(import_algorithm),
        key_length_algorithm(key_length_algorithm),
        extractable(extractable),
        usages(usages) {}

  const scoped_refptr<base::SingleThreadTaskRunner> origin_thread;
  Status status;
  WebCryptoResult result;

  const WebCryptoAlgorithm algorithm;
  const WebCryptoKey base_key;
  const WebCryptoAlgorithm import_algorithm;
  const WebCryptoAlgorithm key_length_algorithm;
  const bool extractable;
  const WebCryptoKeyUsageMask usages;

  WebCryptoKey derived_key;
};

// --------------------------------------------------------------------
// Wrapper functions
// --------------------------------------------------------------------
//
// * The methods named Do*() run on the crypto thread.
// * The methods named Do*Reply() run on the origin thread, and hand the result
//   to Complete*() once the page that asked runs tasks.

void CompleteGenerateKey(std::unique_ptr<GenerateKeyState> state) {
  if (state->status.IsError()) {
    CompleteWithError(state->status, &state->result);
  } else {
    state->generate_key_result.Complete(&state->result);
  }
}

void DoGenerateKeyReply(std::unique_ptr<GenerateKeyState> state) {
  WebCryptoResult result = state->result;
  result.RunReply(base::BindOnce(CompleteGenerateKey, std::move(state)));
}

void DoGenerateKey(std::unique_ptr<GenerateKeyState> passed_state) {
  GenerateKeyState* const state = passed_state.get();
  if (state->result.Cancelled()) {
    return;
  }
  state->status =
      webcrypto::GenerateKey(state->algorithm, state->extractable,
                             state->usages, &state->generate_key_result);
  state->origin_thread->PostTask(
      FROM_HERE, base::BindOnce(DoGenerateKeyReply, std::move(passed_state)));
}

void CompleteDeriveBits(std::unique_ptr<DeriveBitsState> state) {
  CompleteWithBufferOrError(state->status, state->derived_bytes,
                            &state->result);
}

void DoDeriveBitsReply(std::unique_ptr<DeriveBitsState> state) {
  WebCryptoResult result = state->result;
  result.RunReply(base::BindOnce(CompleteDeriveBits, std::move(state)));
}

void DoDeriveBits(std::unique_ptr<DeriveBitsState> passed_state) {
  DeriveBitsState* const state = passed_state.get();
  if (state->result.Cancelled()) {
    return;
  }
  state->status =
      webcrypto::DeriveBits(state->algorithm, state->base_key,
                            state->length_bits, &state->derived_bytes);
  state->origin_thread->PostTask(
      FROM_HERE, base::BindOnce(DoDeriveBitsReply, std::move(passed_state)));
}

void CompleteDeriveKey(std::unique_ptr<DeriveKeyState> state) {
  CompleteWithKeyOrError(state->status, state->derived_key, &state->result);
}

void DoDeriveKeyReply(std::unique_ptr<DeriveKeyState> state) {
  WebCryptoResult result = state->result;
  result.RunReply(base::BindOnce(CompleteDeriveKey, std::move(state)));
}

void DoDeriveKey(std::unique_ptr<DeriveKeyState> passed_state) {
  DeriveKeyState* const state = passed_state.get();
  if (state->result.Cancelled()) {
    return;
  }
  state->status = webcrypto::DeriveKey(
      state->algorithm, state->base_key, state->import_algorithm,
      state->key_length_algorithm, state->extractable, state->usages,
      &state->derived_key);
  state->origin_thread->PostTask(
      FROM_HERE, base::BindOnce(DoDeriveKeyReply, std::move(passed_state)));
}

}  // namespace

// static
void WebCryptoImpl::Encrypt(const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& key,
                            const std::vector<uint8_t>& data,
                            WebCryptoResult result) {
  DCHECK(!algorithm.IsNull());
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::Encrypt(algorithm, key, data, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::Decrypt(const WebCryptoAlgorithm& algorithm,
                            const WebCryptoKey& key,
                            const std::vector<uint8_t>& data,
                            WebCryptoResult result) {
  DCHECK(!algorithm.IsNull());
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::Decrypt(algorithm, key, data, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::Digest(const WebCryptoAlgorithm& algorithm,
                           const std::vector<uint8_t>& data,
                           WebCryptoResult result) {
  DCHECK(!algorithm.IsNull());
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::Digest(algorithm, data, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::GenerateKey(
    const WebCryptoAlgorithm& algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoResult result,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner) {
  DCHECK(!algorithm.IsNull());
  if (result.Cancelled()) {
    return;
  }

  const WebCryptoAlgorithmId id = algorithm.Id();
  if (id == kWebCryptoAlgorithmIdRsaOaep || id == kWebCryptoAlgorithmIdRsaPss ||
      id == kWebCryptoAlgorithmIdRsaSsaPkcs1v1_5) {
    auto state = std::make_unique<GenerateKeyState>(
        algorithm, extractable, usages, result, std::move(task_runner));
    if (!CryptoThreadPool::PostTask(
            FROM_HERE, base::BindOnce(DoGenerateKey, std::move(state)))) {
      CompleteWithThreadPoolError(&result);
    }
    return;
  }

  GenerateKeyResult generate_key_result;
  const Status status = webcrypto::GenerateKey(algorithm, extractable, usages,
                                               &generate_key_result);
  if (status.IsError()) {
    CompleteWithError(status, &result);
  } else {
    generate_key_result.Complete(&result);
  }
}

// static
void WebCryptoImpl::ImportKey(WebCryptoKeyFormat format,
                              const std::vector<uint8_t>& key_data,
                              const WebCryptoAlgorithm& algorithm,
                              bool extractable,
                              WebCryptoKeyUsageMask usages,
                              WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  WebCryptoKey key;
  const Status status = webcrypto::ImportKey(format, key_data, algorithm,
                                             extractable, usages, &key);
  if (status.IsSuccess()) {
    DCHECK(key.Handle());
    DCHECK(!key.Algorithm().IsNull());
    DCHECK_EQ(extractable, key.Extractable());
  }
  CompleteWithKeyOrError(status, key, &result);
}

// static
void WebCryptoImpl::ExportKey(WebCryptoKeyFormat format,
                              const WebCryptoKey& key,
                              WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::ExportKey(format, key, &buffer);
  if (format != kWebCryptoKeyFormatJwk) {
    CompleteWithBufferOrError(status, buffer, &result);
    return;
  }

  if (status.IsError()) {
    CompleteWithError(status, &result);
  } else {
    result.CompleteWithJson(base::as_string_view(buffer));
  }
}

// static
void WebCryptoImpl::Sign(const WebCryptoAlgorithm& algorithm,
                         const WebCryptoKey& key,
                         const std::vector<uint8_t>& data,
                         WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status = webcrypto::Sign(algorithm, key, data, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::VerifySignature(const WebCryptoAlgorithm& algorithm,
                                    const WebCryptoKey& key,
                                    const std::vector<uint8_t>& signature,
                                    const std::vector<uint8_t>& data,
                                    WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  bool verify_result = false;
  const Status status =
      webcrypto::Verify(algorithm, key, signature, data, &verify_result);
  if (status.IsError()) {
    CompleteWithError(status, &result);
  } else {
    result.CompleteWithBoolean(verify_result);
  }
}

// static
void WebCryptoImpl::WrapKey(WebCryptoKeyFormat format,
                            const WebCryptoKey& key,
                            const WebCryptoKey& wrapping_key,
                            const WebCryptoAlgorithm& wrap_algorithm,
                            WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status =
      webcrypto::WrapKey(format, key, wrapping_key, wrap_algorithm, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::UnwrapKey(WebCryptoKeyFormat format,
                              const std::vector<uint8_t>& wrapped_key,
                              const WebCryptoKey& wrapping_key,
                              const WebCryptoAlgorithm& unwrap_algorithm,
                              const WebCryptoAlgorithm& unwrapped_key_algorithm,
                              bool extractable,
                              WebCryptoKeyUsageMask usages,
                              WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  WebCryptoKey unwrapped_key;
  const Status status = webcrypto::UnwrapKey(
      format, wrapped_key, wrapping_key, unwrap_algorithm,
      unwrapped_key_algorithm, extractable, usages, &unwrapped_key);
  CompleteWithKeyOrError(status, unwrapped_key, &result);
}

// static
void WebCryptoImpl::DeriveBits(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& base_key,
    std::optional<unsigned int> length_bits,
    WebCryptoResult result,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner) {
  if (result.Cancelled()) {
    return;
  }

  // PBKDF2 can potentially be slow when passed a very large iteration count.
  if (algorithm.Id() == kWebCryptoAlgorithmIdPbkdf2) {
    auto state = std::make_unique<DeriveBitsState>(
        algorithm, base_key, length_bits, result, std::move(task_runner));
    if (!CryptoThreadPool::PostTask(
            FROM_HERE, base::BindOnce(DoDeriveBits, std::move(state)))) {
      CompleteWithThreadPoolError(&result);
    }
    return;
  }

  std::vector<uint8_t> buffer;
  const Status status =
      webcrypto::DeriveBits(algorithm, base_key, length_bits, &buffer);
  CompleteWithBufferOrError(status, buffer, &result);
}

// static
void WebCryptoImpl::DeriveKey(
    const WebCryptoAlgorithm& algorithm,
    const WebCryptoKey& base_key,
    const WebCryptoAlgorithm& import_algorithm,
    const WebCryptoAlgorithm& key_length_algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoResult result,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner) {
  if (result.Cancelled()) {
    return;
  }

  // PBKDF2 can potentially be slow when passed a very large iteration count.
  if (algorithm.Id() == kWebCryptoAlgorithmIdPbkdf2) {
    auto state = std::make_unique<DeriveKeyState>(
        algorithm, base_key, import_algorithm, key_length_algorithm,
        extractable, usages, result, std::move(task_runner));
    if (!CryptoThreadPool::PostTask(
            FROM_HERE, base::BindOnce(DoDeriveKey, std::move(state)))) {
      CompleteWithThreadPoolError(&result);
    }
    return;
  }

  WebCryptoKey derived_key;
  const Status status = webcrypto::DeriveKey(
      algorithm, base_key, import_algorithm, key_length_algorithm, extractable,
      usages, &derived_key);
  CompleteWithKeyOrError(status, derived_key, &result);
}

// static
void WebCryptoImpl::EncapsulateKey(
    const WebCryptoAlgorithm& encapsulation_algorithm,
    const WebCryptoKey& encapsulation_key,
    const WebCryptoAlgorithm& shared_key_algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  EncapsulateKeyResult encapsulate_key_result;
  const Status status = webcrypto::EncapsulateKey(
      encapsulation_algorithm, encapsulation_key, shared_key_algorithm,
      extractable, usages, &encapsulate_key_result);
  if (status.IsError()) {
    CompleteWithError(status, &result);
  } else {
    encapsulate_key_result.Complete(&result);
  }
}

// static
void WebCryptoImpl::EncapsulateBits(
    const WebCryptoAlgorithm& encapsulation_algorithm,
    const WebCryptoKey& encapsulation_key,
    WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  EncapsulateBitsResult encapsulate_bits_result;
  const Status status = webcrypto::EncapsulateBits(
      encapsulation_algorithm, encapsulation_key, &encapsulate_bits_result);
  if (status.IsError()) {
    CompleteWithError(status, &result);
  } else {
    encapsulate_bits_result.Complete(&result);
  }
}

// static
void WebCryptoImpl::DecapsulateKey(
    const WebCryptoAlgorithm& decapsulation_algorithm,
    const WebCryptoKey& decapsulation_key,
    const std::vector<uint8_t>& ciphertext,
    const WebCryptoAlgorithm& shared_key_algorithm,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  WebCryptoKey shared_key;
  const Status status = webcrypto::DecapsulateKey(
      decapsulation_algorithm, decapsulation_key, ciphertext,
      shared_key_algorithm, extractable, usages, &shared_key);
  CompleteWithKeyOrError(status, shared_key, &result);
}

// static
void WebCryptoImpl::DecapsulateBits(
    const WebCryptoAlgorithm& decapsulation_algorithm,
    const WebCryptoKey& decapsulation_key,
    const std::vector<uint8_t>& ciphertext,
    WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  std::vector<uint8_t> shared_bits;
  const Status status = webcrypto::DecapsulateBits(
      decapsulation_algorithm, decapsulation_key, ciphertext, &shared_bits);
  CompleteWithBufferOrError(status, shared_bits, &result);
}

// static
void WebCryptoImpl::GetPublicKey(const WebCryptoKey& key,
                                 WebCryptoKeyUsageMask usages,
                                 WebCryptoResult result) {
  if (result.Cancelled()) {
    return;
  }

  WebCryptoKey public_key;
  const Status status = webcrypto::GetPublicKey(key, usages, &public_key);
  CompleteWithKeyOrError(status, public_key, &result);
}

// static
bool WebCryptoImpl::Supports(WebCryptoOperation op,
                             const WebCryptoAlgorithm& algorithm,
                             std::optional<unsigned int> length_bits) {
  return webcrypto::Supports(op, algorithm, length_bits);
}

// static
bool WebCryptoImpl::GetKeyLength(const WebCryptoAlgorithm& key_length_algorithm,
                                 std::optional<unsigned int>* length_bits) {
  const Status status =
      webcrypto::GetKeyLength(key_length_algorithm, length_bits);
  return !status.IsError();
}

// static
bool WebCryptoImpl::SerializeKeyForClone(const WebCryptoKey& key,
                                         std::vector<uint8_t>& key_data) {
  return webcrypto::SerializeKeyForClone(key, &key_data);
}

// static
bool WebCryptoImpl::DeserializeKeyForClone(
    const WebCryptoKeyAlgorithm& algorithm,
    WebCryptoKeyType type,
    bool extractable,
    WebCryptoKeyUsageMask usages,
    base::span<const uint8_t> key_data,
    WebCryptoKey& key) {
  return webcrypto::DeserializeKeyForClone(algorithm, type, extractable, usages,
                                           key_data, &key);
}

}  // namespace mitto::webcrypto
