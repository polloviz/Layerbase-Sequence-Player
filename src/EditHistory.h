#pragma once
#include <optional>
#include <vector>

// Values contain parameters/references, never copies of decoded frames.
template<class T> class EditHistory {
public:
    void reset(const T& value) { current=value; pending.reset(); previous.clear(); following.clear(); }
    void observe(const T& value, bool dragging) {
        if(!current) { reset(value); return; }
        if(!(value==*current)) {
            if(!pending) pending=current;
            current=value;
        }
        if(!dragging) flush();
    }
    void flush() {
        if(pending && !(*pending==*current)) {
            previous.push_back(*pending);
            if(previous.size()>100) previous.erase(previous.begin());
            following.clear();
        }
        pending.reset();
    }
    bool canUndo() const { return !previous.empty() || (pending && !(*pending==*current)); }
    bool canRedo() const { return !following.empty() && !pending; }
    std::optional<T> undo() {
        flush(); if(previous.empty()) return {};
        following.push_back(*current); current=previous.back(); previous.pop_back(); return current;
    }
    std::optional<T> redo() {
        flush(); if(following.empty()) return {};
        previous.push_back(*current); current=following.back(); following.pop_back(); return current;
    }
private:
    std::optional<T> current,pending;
    std::vector<T> previous,following;
};
