module;
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string_view>

module Core.ArtifactString;

namespace ArtifactCore {

String& String::append(const char* s, size_t len) {
    if (!s || !len) {
        return *this;
    }

    const bool alias = s >= data_ && s < data_ + len_;
    const size_t aliasOffset = alias ? static_cast<size_t>(s - data_) : 0;
    const size_t nl = len_ + len;
    if (nl > cap_) {
        grow(nl);
    }
    if (alias) {
        s = data_ + aliasOffset;
    }
    std::memmove(data_ + len_, s, len);
    len_ = nl;
    data_[len_] = '\0';
    return *this;
}

void String::releaseHeap() {
    if (!isSmall()) {
        ::operator delete(data_);
    }
    data_ = small_;
    len_ = 0;
    cap_ = kSmallCapacity;
    small_[0] = '\0';
}

void String::moveAssign(String& o) {
    if (o.isSmall()) {
        releaseHeap();
        assign(o.data_, o.len_);
        o.clear();
        return;
    }

    releaseHeap();
    data_ = o.data_;
    len_ = o.len_;
    cap_ = o.cap_;
    o.initSmall();
}

void String::grow(size_t minCapacity) {
    size_t newCapacity = cap_ ? cap_ * 2 : kSmallCapacity;
    if (newCapacity < minCapacity) {
        newCapacity = minCapacity;
    }

    char* newData = static_cast<char*>(::operator new(newCapacity + 1));
    std::memmove(newData, data_, len_);
    newData[len_] = '\0';

    if (!isSmall()) {
        ::operator delete(data_);
    }

    data_ = newData;
    cap_ = newCapacity;
}

void String::assign(const char* s, size_t len) {
    if (!s || !len) {
        clear();
        return;
    }

    if (len > cap_) {
        grow(len);
    }

    std::memmove(data_, s, len);
    len_ = len;
    data_[len_] = '\0';
}

String& String::replace(size_t pos, size_t count, const char* s) {
    if (pos > len_) {
        return *this;
    }
    const size_t replLen = s ? std::strlen(s) : 0;
    if (count > len_ - pos) {
        count = len_ - pos;
    }
    const size_t tailLen = len_ - pos - count;
    String out;
    out.reserve(len_ - count + replLen);
    out.append(data_, pos);
    out.append(s, replLen);
    out.append(data_ + pos + count, tailLen);
    swap(out);
    return *this;
}

String& String::replace(size_t pos, size_t count, std::string_view s) {
    if (pos > len_) {
        return *this;
    }
    if (count > len_ - pos) {
        count = len_ - pos;
    }
    const size_t tailLen = len_ - pos - count;
    String out;
    out.reserve(len_ - count + s.size());
    out.append(data_, pos);
    out.append(s);
    out.append(data_ + pos + count, tailLen);
    swap(out);
    return *this;
}

int String::toInt(bool* ok) const {
    if(!data_){if(ok)*ok=false;return 0;}
    char* end=nullptr; long v=std::strtol(data_,&end,10);
    if(ok)*ok=(end!=data_); return(int)v;
}

double String::toDouble(bool* ok) const {
    if(!data_){if(ok)*ok=false;return 0.0;}
    char* end=nullptr; double v=std::strtod(data_,&end);
    if(ok)*ok=(end!=data_); return v;
}

} // namespace ArtifactCore
