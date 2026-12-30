/* Galaxy J3 2017 camera HAL: small C++ wrapper around the C metadata functions */
#pragma once

#include <system/camera_metadata.h>

#include <vector>

class Metadata {
  public:
    explicit Metadata(const camera_metadata_t* from = nullptr, size_t entries = 160, size_t data = 6144) {
        mData = allocate_camera_metadata(
                entries + (from ? get_camera_metadata_entry_count(from) : 0),
                data + (from ? get_camera_metadata_data_count(from) : 0));
        if (from && mData) append_camera_metadata(mData, from);
    }
    ~Metadata() {
        if (mData) free_camera_metadata(mData);
    }
    Metadata(const Metadata&) = delete;
    Metadata& operator=(const Metadata&) = delete;

    void set(uint32_t tag, const void* data, size_t count) {
        if (!mData) return;
        camera_metadata_entry_t e;
        const int ret = find_camera_metadata_entry(mData, tag, &e) == 0
                                ? update_camera_metadata_entry(mData, e.index, data, count, nullptr)
                                : add_camera_metadata_entry(mData, tag, data, count);
        if (ret) mFailed = true;
    }
    void u8(uint32_t tag, std::vector<uint8_t> v) { set(tag, v.data(), v.size()); }
    void i32(uint32_t tag, std::vector<int32_t> v) { set(tag, v.data(), v.size()); }
    void i64(uint32_t tag, std::vector<int64_t> v) { set(tag, v.data(), v.size()); }
    void f32(uint32_t tag, std::vector<float> v) { set(tag, v.data(), v.size()); }
    void rational(uint32_t tag, std::vector<camera_metadata_rational_t> v) { set(tag, v.data(), v.size()); }

    camera_metadata_t* get() const { return mData; }
    bool ok() const { return mData && !mFailed; }
    camera_metadata_t* release() {
        camera_metadata_t* m = mData;
        mData = nullptr;
        if (m) sort_camera_metadata(m);
        return m;
    }

  private:
    camera_metadata_t* mData;
    bool mFailed = false;
};

/* read access; index i of the entry or the fallback */
struct Settings {
    const camera_metadata_t* m;

    bool find(uint32_t tag, camera_metadata_ro_entry_t* e) const {
        return m && find_camera_metadata_ro_entry(m, tag, e) == 0 && e->count > 0;
    }
    int u8(uint32_t tag, int fallback) const {
        camera_metadata_ro_entry_t e;
        return find(tag, &e) ? e.data.u8[0] : fallback;
    }
    int i32(uint32_t tag, int fallback, size_t i = 0) const {
        camera_metadata_ro_entry_t e;
        return find(tag, &e) && e.count > i ? e.data.i32[i] : fallback;
    }
    int64_t i64(uint32_t tag, int64_t fallback) const {
        camera_metadata_ro_entry_t e;
        return find(tag, &e) ? e.data.i64[0] : fallback;
    }
    double f64(uint32_t tag, size_t i, double fallback) const {
        camera_metadata_ro_entry_t e;
        return find(tag, &e) && e.count > i ? e.data.d[i] : fallback;
    }
};
