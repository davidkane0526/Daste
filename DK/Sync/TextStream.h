#pragma once
#include "TextWire.h"
#include <algorithm>
namespace dk::sync::wire {
// One bounded message at a time. Caller retains unconsumed input and handles each message.
class TextStream {
    Bytes buffer_;
    std::size_t target_=header;
    bool failed_=false;
    Protocol protocol_;
public:
    explicit TextStream(Protocol protocol=Protocol::TextV1):protocol_(protocol){}
    enum class State { NeedInput, MessageReady, Failed };
    struct Result { State state; std::size_t consumed; std::optional<Message> message; };
    Result feed(std::span<const std::uint8_t> input) {
        if(failed_) return {State::Failed,0,{}};
        std::size_t consumed=0;
        while(!input.empty()) {
            const auto n=(std::min)(target_-buffer_.size(),input.size());
            buffer_.insert(buffer_.end(),input.begin(),input.begin()+n);
            input=input.subspan(n);consumed+=n;
            if(buffer_.size()!=target_) break;
            if(target_==header) {
                auto size=bodyLength(buffer_,protocol_);
                if(!size) {failed_=true;buffer_.clear();return {State::Failed,consumed,{}};}
                target_=header+*size;
            } else {
                auto msg=decode(buffer_,protocol_);buffer_.clear();target_=header;
                if(!msg) {failed_=true;return {State::Failed,consumed,{}};}
                return {State::MessageReady,consumed,std::move(msg)};
            }
        }
        return {State::NeedInput,consumed,{}};
    }
    bool cleanEnd() const noexcept {return !failed_&&buffer_.empty();}
};
}
