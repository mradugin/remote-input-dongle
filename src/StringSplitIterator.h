#pragma once

#include <Arduino.h>

class StringSplitIterator
{
public:
    StringSplitIterator(const String& s, const String& sep, int start = 0);

    bool next(String& token);

private:
    String s_;
    String sep_;
    int pos_ = 0;
};
