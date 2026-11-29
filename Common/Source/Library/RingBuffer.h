/*
 * LK8000 Tactical Flight Computer -  WWW.LK8000.IT
 * Released under GNU/GPL License v.2 or later
 * See CREDITS.TXT file for authors and copyrights
 *
 * File:   RingBuffer.h
 * Author: Bruno de Lacheisserie
 */
#pragma once

#include <cstddef>
#include <deque>

/*
  RingBuffer is a fixed-size circular buffer implemented using std::deque.
  When the buffer reaches its maximum size, the oldest element is removed
  to make room for new elements.
*/
template <typename Tp, size_t Size>
class RingBuffer final {
 public:
  using const_iterator = typename std::deque<Tp>::const_iterator;

  RingBuffer() = default;

  RingBuffer(RingBuffer&&) = default;
  RingBuffer& operator=(RingBuffer&&) = default;

  RingBuffer(const RingBuffer&) = default;
  RingBuffer& operator=(const RingBuffer&) = default;

  void push(Tp&& value) {
    if (mBuffer.size() == MaxSize) {
      mBuffer.pop_back();
    }
    mBuffer.push_front(std::forward<Tp>(value));
  }

  size_t size() const {
    return mBuffer.size();
  }

  const_iterator begin() const {
    return mBuffer.begin();
  }

  const_iterator end() const {
    return mBuffer.end();
  }

  const Tp& operator[](size_t index) const {
    return mBuffer[index];
  }

 private:
  std::deque<Tp> mBuffer;
  static constexpr size_t MaxSize = Size;
};
