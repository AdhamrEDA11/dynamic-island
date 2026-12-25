#pragma once

namespace di {

// A minimal owning pointer for COM interfaces.
//
// The project does not take a dependency on WRL or ATL: this is the whole of
// what the island needs from a smart pointer, and it keeps the build free of
// anything beyond the Windows SDK.
template <typename T>
class Com {
public:
    Com() = default;

    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;

    Com(Com&& other) noexcept : pointer_(other.pointer_) { other.pointer_ = nullptr; }

    Com& operator=(Com&& other) noexcept {
        if (this != &other) {
            Reset();
            pointer_ = other.pointer_;
            other.pointer_ = nullptr;
        }
        return *this;
    }

    ~Com() { Reset(); }

    // For a factory method's `T**` out-parameter.
    T** Put() {
        Reset();
        return &pointer_;
    }

    T* Get() const { return pointer_; }
    T* operator->() const { return pointer_; }
    explicit operator bool() const { return pointer_ != nullptr; }

    void Reset() {
        if (pointer_ != nullptr) {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

    void Attach(T* pointer) {
        Reset();
        pointer_ = pointer;
    }

private:
    T* pointer_ = nullptr;
};

}  // namespace di
