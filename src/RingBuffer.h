#pragma once

#include <cstdint>
#include <cstring>
#include <atomic>

// Single-producer / single-consumer ring buffer.
// write() may only be called from the producer task;
// read(), peek(), consume() and discard() only from the consumer task.
class RingBuffer {
public:
    explicit RingBuffer(size_t size);
    ~RingBuffer();

    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;

    size_t write(const uint8_t* data, size_t length);

    size_t read(uint8_t* data, size_t length);

    // Copies up to length bytes without removing them.
    size_t peek(uint8_t* data, size_t length) const;

    // Removes up to length bytes that were previously peeked.
    size_t consume(size_t length);

    // Consumer-side drop of everything currently buffered.
    size_t discard() { return consume(availableForRead()); }

    size_t availableForWrite() const;

    size_t availableForRead() const;

    bool isEmpty() const;
    bool isFull() const;

private:
    uint8_t* buffer_;
    size_t size_;
    std::atomic<size_t> readIndex_;
    std::atomic<size_t> writeIndex_;
    std::atomic<size_t> available_;
};
