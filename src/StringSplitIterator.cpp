#include "StringSplitIterator.h"

StringSplitIterator::StringSplitIterator(const String& s, const String& sep, int start): s_(s), sep_(sep), pos_(start)
{
}

bool StringSplitIterator::next(String& token) {
    if (sep_.length() <= 0) return false;
    if (pos_ >= 0)
    {
        int next = s_.indexOf(sep_, pos_);
        if (next >= 0)
        {
            token = s_.substring(pos_, next);
            pos_ = next + sep_.length();
        }
        else
        {
            token = s_.substring(pos_);
            pos_ = -1;
        }
        return true;
    }
    return false;
} 