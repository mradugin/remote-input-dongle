#include "RingBuffer.h"
#include <algorithm>

RingBuffer::RingBuffer(size_t size) 
    : size_(size), readIndex_(0), writeIndex_(0), available_(0) {
    buffer_ = new uint8_t[size];
}

RingBuffer::~RingBuffer() {
    delete[] buffer_;
}

size_t RingBuffer::write(const uint8_t* data, size_t length) {
    if (length == 0) return 0;
    
    size_t available = availableForWrite();
    if (available == 0) return 0;
    
    size_t toWrite = std::min(length, available);
    size_t writeIndex = writeIndex_.load(std::memory_order_relaxed);
    
    // Write data in one or two chunks (if wrapping around)
    size_t firstChunk = std::min(toWrite, size_ - writeIndex);
    memcpy(buffer_ + writeIndex, data, firstChunk);
    
    if (firstChunk < toWrite) {
        // Wrap around to beginning of buffer
        memcpy(buffer_, data + firstChunk, toWrite - firstChunk);
    }
    
    // Update write index atomically
    writeIndex_.store((writeIndex + toWrite) % size_, std::memory_order_release);
    available_.fetch_add(toWrite, std::memory_order_release);
    
    return toWrite;
}

size_t RingBuffer::read(uint8_t* data, size_t length) {
    if (length == 0) return 0;
    
    size_t available = availableForRead();
    if (available == 0) return 0;
    
    size_t toRead = std::min(length, available);
    size_t readIndex = readIndex_.load(std::memory_order_relaxed);
    
    // Read data in one or two chunks (if wrapping around)
    size_t firstChunk = std::min(toRead, size_ - readIndex);
    memcpy(data, buffer_ + readIndex, firstChunk);
    
    if (firstChunk < toRead) {
        // Wrap around to beginning of buffer
        memcpy(data + firstChunk, buffer_, toRead - firstChunk);
    }
    
    // Update read index atomically
    readIndex_.store((readIndex + toRead) % size_, std::memory_order_release);
    available_.fetch_sub(toRead, std::memory_order_release);
    
    return toRead;
}

size_t RingBuffer::availableForWrite() const {
    return size_ - available_.load(std::memory_order_acquire);
}

size_t RingBuffer::availableForRead() const {
    return available_.load(std::memory_order_acquire);
}

void RingBuffer::clear() {
    readIndex_.store(0, std::memory_order_relaxed);
    writeIndex_.store(0, std::memory_order_relaxed);
    available_.store(0, std::memory_order_relaxed);
}

bool RingBuffer::isEmpty() const {
    return available_.load(std::memory_order_acquire) == 0;
}

bool RingBuffer::isFull() const {
    return available_.load(std::memory_order_acquire) == size_;
}
