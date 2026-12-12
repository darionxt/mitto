// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// document.cookie through the Session. A read asks over the channel and waits
// on the main thread for the answer, which the I/O thread hands over, as
// Blink's CookieJar waits for the browser in a synchronous call. A write goes
// without an answer, and the channel keeps the order, so a read after it, and
// a request after it, see the cookie.
//
// The CookieStore's questions and changes go over the same channel, and their
// answers come back to the main thread as tasks of their own, as Mojo replies
// do.
//
// Upstream: third_party/blink/renderer/core/loader/cookie_jar.cc

#ifndef MITTO_PAGE_SESSION_COOKIE_JAR_H_
#define MITTO_PAGE_SESSION_COOKIE_JAR_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <set>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "base/synchronization/condition_variable.h"
#include "base/synchronization/lock.h"
#include "base/task/single_thread_task_runner.h"
#include "base/thread_annotations.h"
#include "mitto/dom/cookie_jar.h"
#include "mitto/page/page_reporter.h"
#include "mitto/page_messages.h"

namespace mitto {

class SessionCookieJar final : public CookieJar {
 public:
  SessionCookieJar();

  SessionCookieJar(const SessionCookieJar&) = delete;
  SessionCookieJar& operator=(const SessionCookieJar&) = delete;

  ~SessionCookieJar() override;

  // On the main thread, before the first read or write: how frames go to the
  // Session.
  void SetSend(SendFrame send);
  // How many cookie lines scripts have set through document.cookie, which a
  // navigation that waits compares with to tell a new one from the same.
  uint64_t cookie_writes() const { return cookie_writes_; }

  // CookieJar, on the main thread:
  std::u16string Cookies() override;
  void SetCookie(const std::u16string& line) override;
  void GetForCookieStore(PageCookieStoreGet get, CookiesAnswer answer) override;
  void SetForCookieStore(PageCookieStoreSet set, StoredAnswer answer) override;
  void ListenForCookieStore(uint64_t document,
                            ChangeListener listener) override;

  // On the I/O thread: the Session's answer to question `number`. Returns
  // false if no read waits for that answer, which the Page refuses.
  bool Answer(uint64_t number, std::string line);
  // On the I/O thread: the Session's answers to the CookieStore's questions,
  // and the changes it tells of. Each returns false for an answer to a
  // question that was not asked, which the Page refuses.
  bool AnswerCookieStoreGet(PageCookieStoreCookies cookies);
  bool AnswerCookieStoreSet(uint64_t number, bool stored);
  // Returns false for a change of a subscription that no document's
  // CookieStore made, which the Page refuses.
  bool CookieStoreChanged(PageCookieStoreChange change);

 private:
  // On the main thread: hands a change to its document's listener, if its
  // subscription is the one that listens.
  void DeliverCookieStoreChange(PageCookieStoreChange change);

  SendFrame send_;
  base::Lock lock_;
  base::ConditionVariable answered_{&lock_};
  // The question that a read waits for the answer to, if one does.
  std::optional<uint64_t> question_ GUARDED_BY(lock_);
  // Main thread only.
  uint64_t cookie_writes_ = 0;
  std::optional<std::string> answer_ GUARDED_BY(lock_);
  // Only the main thread asks.
  uint64_t last_question_ = 0;

  // The CookieStore's: on the main thread, what waits for each answer, and
  // the listener; for the I/O thread, the numbers of the questions asked.
  scoped_refptr<base::SingleThreadTaskRunner> main_thread_;
  std::map<uint64_t, CookiesAnswer> cookie_store_gets_;
  std::map<uint64_t, StoredAnswer> cookie_store_sets_;
  // The listener of each document that listens, by the document's ID, with
  // the number of its subscription, which no other has had, so that a change
  // that the Session sent for an earlier one goes unheard, as it goes with
  // Blink's pipe.
  struct CookieStoreListener {
    uint64_t subscription = 0;
    ChangeListener listener;
  };
  std::map<uint64_t, CookieStoreListener> cookie_store_listeners_;
  // The number of the last subscription, which the I/O thread reads too.
  uint64_t last_cookie_store_subscription_ GUARDED_BY(lock_) = 0;
  uint64_t last_cookie_store_question_ = 0;
  std::set<uint64_t> cookie_store_questions_ GUARDED_BY(lock_);
};

}  // namespace mitto

#endif  // MITTO_PAGE_SESSION_COOKIE_JAR_H_
