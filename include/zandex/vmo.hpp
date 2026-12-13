// zdex::Vmo: a virtual memory object by typed handle (<instantos/vmo.h>).
#pragma once

#include <zandex/handle.hpp>
#include <instantos/vmo.h>

namespace zdex {

class Vmo : public Typed<Type::Vmo> {
public:
    using Typed::Typed;
    Vmo() = default;
    Vmo(Typed<Type::Vmo>&& h) : Typed(static_cast<Typed<Type::Vmo>&&>(h)) {}

    static Vmo create(uint64_t size, Status* status = nullptr) {
        const int64_t r = vmo_create(size);
        if (status) status->value = r;
        return r < 0 ? Vmo() : Vmo(static_cast<zdex_handle_t>(r));
    }

    Status read(void* buffer, uint64_t count, uint64_t offset) const { return {vmo_read(raw_, buffer, count, offset)}; }
    Status write(const void* buffer, uint64_t count, uint64_t offset) const {
        return {vmo_write(raw_, buffer, count, offset)};
    }
    Status size() const { return {vmo_get_size(raw_)}; }
    Status set_size(uint64_t size) const { return {vmo_set_size(raw_, size)}; }
    Status set_name(const char* name, uint64_t length) const { return {vmo_set_name(raw_, name, length)}; }
    Status info(vmo_info* out) const { return {vmo_get_info(raw_, out)}; }
    // The address it is mapped at (anywhere unless VMO_MAP_FIXED).
    Status map(uint64_t offset, uint64_t length, uint32_t prot, uint64_t addr = 0, uint32_t flags = 0) const {
        return {vmo_map(raw_, addr, offset, length, prot, flags)};
    }
    Vmo snapshot(uint64_t offset, uint64_t size, Status* status = nullptr) const {
        return child(VMO_CHILD_SNAPSHOT_STRICT, offset, size, status);
    }
    Vmo slice(uint64_t offset, uint64_t size, Status* status = nullptr) const {
        return child(VMO_CHILD_SLICE, offset, size, status);
    }

private:
    Vmo child(uint32_t kind, uint64_t offset, uint64_t size, Status* status) const {
        const int64_t r = vmo_create_child(raw_, kind, offset, size);
        if (status) status->value = r;
        return r < 0 ? Vmo() : Vmo(static_cast<zdex_handle_t>(r));
    }
};

} // namespace zdex
