// The tests of the lists on the C++ heap, which are ours.

#include "mitto/dom/heap_value_vector.h"

#include <stddef.h>

#include <utility>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Objects from this number on count when they go. Those of other tests go at
// any time.
constexpr int kFirstCounted = 1000;
int g_destroyed_objects = 0;

class Object final : public cppgc::GarbageCollected<Object> {
 public:
  explicit Object(int number) : number_(number) {}
  Object(const Object&) = delete;
  Object& operator=(const Object&) = delete;
  ~Object() {
    if (number_ >= kFirstCounted) {
      ++g_destroyed_objects;
    }
  }

  void Trace(cppgc::Visitor*) const {}

  int number() const { return number_; }

 private:
  const int number_;
};

// An object with a place, as a fragment has an offset.
struct Item {
  CPPGC_DISALLOW_NEW();

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(object); }

  cppgc::Member<Object> object;
  int place = 0;
};

class Holder final : public cppgc::GarbageCollected<Holder> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items); }

  HeapValueVector<Item> items;
};

class WeakHolder final : public cppgc::GarbageCollected<WeakHolder> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items); }

  WeakHeapVector<Object> items;
};

class SetHolder final : public cppgc::GarbageCollected<SetHolder> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items); }

  WeakHeapSet<Object> items;
};

Item NewItem(int number) {
  return {.object = bindings::MakeGarbageCollected<Object>(number),
          .place = number * 10};
}

// Of what is there, without the places of what is gone.
std::vector<int> Numbers(const WeakHeapSet<Object>& items) {
  std::vector<int> numbers;
  for (size_t i = 0; i < items.size(); ++i) {
    if (const Object* const object = items[i]) {
      numbers.push_back(object->number());
    }
  }
  return numbers;
}

std::vector<int> Numbers(const HeapValueVector<Item>& items) {
  std::vector<int> numbers;
  for (const Item& item : items) {
    numbers.push_back(item.object ? item.object->number() : -1);
  }
  return numbers;
}

TEST(HeapValueVectorTest, AddsAndRemoves) {
  BoxTreeForTest tree;
  HeapValueVector<Item> items;
  EXPECT_TRUE(items.empty());
  for (int number = 0; number < 10; ++number) {
    items.push_back(NewItem(number));
  }
  EXPECT_TRUE(
      (Numbers(items) == std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}));
  EXPECT_EQ(items.front().place, 0);
  EXPECT_EQ(items.back().place, 90);

  items.EraseAt(3);
  items.pop_back();
  items.insert(0, items[5]);
  EXPECT_TRUE((Numbers(items) == std::vector<int>{6, 0, 1, 2, 4, 5, 6, 7, 8}));

  items.resize(2);
  items.resize(3);
  EXPECT_TRUE((Numbers(items) == std::vector<int>{6, 0, -1}));
  EXPECT_EQ(items[2].place, 0);

  items.clear();
  EXPECT_EQ(items.size(), 0u);
}

TEST(HeapValueVectorTest, CopiesAreApart) {
  BoxTreeForTest tree;
  HeapValueVector<Item> items;
  items.push_back(NewItem(1));
  HeapValueVector<Item> copy = items;
  copy.push_back(NewItem(2));
  copy[0].place = 5;
  EXPECT_TRUE((Numbers(items) == std::vector<int>{1}));
  EXPECT_EQ(items[0].place, 10);
  EXPECT_TRUE((Numbers(copy) == std::vector<int>{1, 2}));

  items.Append(copy);
  EXPECT_TRUE((Numbers(items) == std::vector<int>{1, 1, 2}));

  const HeapValueVector<Item> moved = std::move(items);
  EXPECT_TRUE((Numbers(moved) == std::vector<int>{1, 1, 2}));
}

TEST(HeapValueVectorTest, KeepsItsObjectsAlive) {
  BoxTreeForTest tree;
  const cppgc::Persistent<Holder> holder =
      bindings::MakeGarbageCollected<Holder>();
  for (int number = 0; number < 100; ++number) {
    holder->items.push_back(NewItem(kFirstCounted + number));
  }
  v8::Isolate::GetCurrent()->LowMemoryNotification();
  EXPECT_EQ(g_destroyed_objects, 0);
  EXPECT_EQ(holder->items.size(), 100u);
  EXPECT_EQ(holder->items[99].object->number(), kFirstCounted + 99);
}

// A loop goes over a copy while script may empty the list and run the
// collector.
TEST(HeapVectorTest, ACopyHoldsWhatTheListDrops) {
  BoxTreeForTest tree;
  HeapVector<Object> list;
  std::vector<cppgc::WeakPersistent<Object>> objects;
  for (int number = 0; number < 100; ++number) {
    Object* const object = bindings::MakeGarbageCollected<Object>(number);
    list.push_back(object);
    objects.emplace_back(object);
  }
  // A copy of a list that holds them weakly holds them too.
  WeakHeapVector<Object> weak_list;
  for (Object* const object : list.ToVector()) {
    weak_list.push_back(object);
  }
  EXPECT_TRUE(list.ToStdVector() == weak_list.ToStdVector());

  const HeapValueVector<cppgc::Member<Object>> copy = weak_list.ToVector();
  list.clear();
  v8::Isolate::GetCurrent()->LowMemoryNotification();
  EXPECT_EQ(copy.size(), objects.size());
  for (size_t i = 0; i < copy.size(); ++i) {
    EXPECT_TRUE(copy[i].Get() == objects[i].Get());
  }
}

TEST(HeapVectorTest, AWeakListIsAsLongAsWhatLives) {
  BoxTreeForTest tree;
  const cppgc::Persistent<WeakHolder> holder =
      bindings::MakeGarbageCollected<WeakHolder>();
  const cppgc::Persistent<Object> kept =
      bindings::MakeGarbageCollected<Object>(0);
  holder->items.PushBackInPlaceOfGone(kept);
  for (int round = 0; round < 20; ++round) {
    for (int number = 1; number <= 100; ++number) {
      holder->items.PushBackInPlaceOfGone(
          bindings::MakeGarbageCollected<Object>(number));
    }
    EXPECT_EQ(holder->items.back()->number(), 100);
    v8::Isolate::GetCurrent()->LowMemoryNotification();
  }
  // What one round adds, and as much again at most.
  EXPECT_TRUE(holder->items.size() < 300);
  EXPECT_TRUE(holder->items[0] == kept.Get());
}

TEST(WeakHeapSetTest, KeepsTheOrderAndNoneTwice) {
  BoxTreeForTest tree;
  const cppgc::Persistent<SetHolder> holder =
      bindings::MakeGarbageCollected<SetHolder>();
  WeakHeapSet<Object>& set = holder->items;
  HeapVector<Object> objects;
  for (int number = 0; number < 6; ++number) {
    objects.push_back(bindings::MakeGarbageCollected<Object>(number));
    set.insert(objects.back());
  }
  set.insert(objects[2]);
  EXPECT_TRUE((Numbers(set) == std::vector<int>{0, 1, 2, 3, 4, 5}));

  set.erase(objects[1]);
  set.erase(objects[1]);
  set.erase(objects[4]);
  EXPECT_TRUE((Numbers(set) == std::vector<int>{0, 2, 3, 5}));
  // One that comes back is the last.
  set.insert(objects[1]);
  EXPECT_TRUE((Numbers(set) == std::vector<int>{0, 2, 3, 5, 1}));
}

// Adding drops the places of what is gone, by which the others move.
TEST(WeakHeapSetTest, FindsWhatHasMoved) {
  BoxTreeForTest tree;
  const cppgc::Persistent<SetHolder> holder =
      bindings::MakeGarbageCollected<SetHolder>();
  WeakHeapSet<Object>& set = holder->items;
  // Without the negative ones, of which the collector may leave some.
  const auto kept_numbers = [&set] {
    std::vector<int> numbers = Numbers(set);
    std::erase_if(numbers, [](int number) { return number < 0; });
    return numbers;
  };
  HeapVector<Object> kept;
  std::vector<int> expected;
  for (int round = 0; round < 20; ++round) {
    for (int number = 1; number <= 100; ++number) {
      set.insert(bindings::MakeGarbageCollected<Object>(-number));
    }
    kept.push_back(bindings::MakeGarbageCollected<Object>(round));
    set.insert(kept.back());
    expected.push_back(round);
    v8::Isolate::GetCurrent()->LowMemoryNotification();
    EXPECT_TRUE(kept_numbers() == expected);
  }
  EXPECT_TRUE(set.size() < 300);
  for (size_t i = 0; i < kept.size(); i += 2) {
    set.erase(kept[i]);
  }
  EXPECT_TRUE(
      (kept_numbers() == std::vector<int>{1, 3, 5, 7, 9, 11, 13, 15, 17, 19}));
}

}  // namespace

}  // namespace mitto
