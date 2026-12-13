// zdex::Directory and zdex::File (<zandex/dir.h>).
#pragma once

#include <zandex/dir.h>
#include <zandex/handle.hpp>

namespace zdex {

class File : public Typed<Type::File> {
public:
    using Typed::Typed;
    File() = default;
    File(Typed<Type::File>&& h) : Typed(static_cast<Typed<Type::File>&&>(h)) {}
};

class Directory : public Typed<Type::Directory> {
public:
    using Typed::Typed;
    Directory() = default;
    Directory(Typed<Type::Directory>&& h) : Typed(static_cast<Typed<Type::Directory>&&>(h)) {}

    // From the namespace: Directory::open_ns("/Users/maya").
    static Directory open_ns(const char* path, uint32_t rights = 0, Status* status = nullptr) {
        const int64_t r = zdex_ns_open(path, ZDEX_OPEN_DIRECTORY, rights);
        if (status) status->value = r;
        return r < 0 ? Directory() : Directory(static_cast<zdex_handle_t>(r));
    }
    Directory open_dir(const char* path, uint32_t rights = 0, Status* status = nullptr) const {
        const int64_t r = zdex_dir_open(raw_, path, ZDEX_OPEN_DIRECTORY, rights);
        if (status) status->value = r;
        return r < 0 ? Directory() : Directory(static_cast<zdex_handle_t>(r));
    }
    File open(const char* path, uint32_t flags = ZDEX_OPEN_READ, Status* status = nullptr) const {
        const int64_t r = zdex_dir_open(raw_, path, flags & ~ZDEX_OPEN_DIRECTORY, 0);
        if (status) status->value = r;
        return r < 0 ? File() : File(static_cast<zdex_handle_t>(r));
    }
    Status read(zdex_dirent* entries, uint32_t count, uint64_t* cookie) const {
        return {zdex_dir_read(raw_, entries, count, cookie)};
    }
    Status stat(const char* path, zdex_stat* out) const { return {zdex_dir_stat(raw_, path, out)}; }
    Status make(const char* path) const { return {zdex_dir_make(raw_, path)}; }
    Status remove(const char* path) const { return {zdex_dir_remove(raw_, path)}; }
    Status rename(const char* from, const Directory& to_dir, const char* to) const {
        return {zdex_dir_rename(raw_, from, to_dir.get(), to)};
    }
    Status bind(const char* ns_path) const { return {zdex_ns_bind(ns_path, raw_)}; }
};

} // namespace zdex
