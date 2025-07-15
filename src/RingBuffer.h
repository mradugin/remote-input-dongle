#pragma once

#include <cstdint>
#include <cstring>
#include <atomic>

class RingBuffer {
public:
    explicit RingBuffer(size_t size);
    ~RingBuffer();
    
    size_t write(const uint8_t* data, size_t length);
    
    size_t read(uint8_t* data, size_t length);
    
    size_t availableForWrite() const;
    
    size_t availableForRead() const;
    
    void clear();
    bool isEmpty() const;
    bool isFull() const;

private:
    uint8_t* buffer_;
    size_t size_;
    std::atomic<size_t> readIndex_;
    std::atomic<size_t> writeIndex_;
    std::atomic<size_t> available_;
};
