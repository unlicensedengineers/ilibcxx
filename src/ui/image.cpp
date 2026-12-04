#include <ui/graphics.hpp>

#include <cstring.hpp>
#include <fcntl.h>
#include <new.hpp>
#include <resizer.hpp>
#include <svg_renderer.hpp>
#include <syscall.hpp>

// stb wants a NULL that converts to any pointer type.
#ifdef NULL
#undef NULL
#endif
#define NULL 0
// stb_image, private to this file.
#define STBI_ASSERT(x) ((void)0)
#define STBI_NO_STDIO
#define STBI_NO_THREAD_LOCALS
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace ui {

namespace {

// The whole file, or null; `size` gets its length.
unsigned char* read_file(const char* path, std::size_t* size) {
    std::Stat stat = {};
    if (!path || std::stat(path, &stat) == static_cast<std::uint64_t>(-1) || stat.st_size == 0) {
        return nullptr;
    }
    const std::Handle file = std::open(path, O_RDONLY);
    if (file == static_cast<std::Handle>(-1)) {
        return nullptr;
    }
    const std::size_t length = static_cast<std::size_t>(stat.st_size);
    unsigned char* bytes = new (std::nothrow) unsigned char[length + 1];
    std::size_t total = 0;
    while (bytes && total < length) {
        const std::uint64_t got = std::read(file, bytes + total, length - total);
        if (got == static_cast<std::uint64_t>(-1) || got == 0) {
            break;
        }
        total += static_cast<std::size_t>(got);
    }
    std::close(file);
    if (!bytes || total != length) {
        delete[] bytes;
        return nullptr;
    }
    bytes[length] = '\0';
    *size = length;
    return bytes;
}

}  // namespace

Image::Image(Image&& other) noexcept : pixels_(other.pixels_), width_(other.width_), height_(other.height_) {
    other.pixels_ = nullptr;
    other.width_ = 0;
    other.height_ = 0;
}

Image& Image::operator=(Image&& other) noexcept {
    if (this != &other) {
        reset();
        pixels_ = other.pixels_;
        width_ = other.width_;
        height_ = other.height_;
        other.pixels_ = nullptr;
        other.width_ = 0;
        other.height_ = 0;
    }
    return *this;
}

Image::~Image() {
    reset();
}

void Image::reset() {
    delete[] pixels_;
    pixels_ = nullptr;
    width_ = 0;
    height_ = 0;
}

bool Image::create(int width, int height, Color fill) {
    reset();
    if (width <= 0 || height <= 0) {
        return false;
    }
    pixels_ = new (std::nothrow) Color[static_cast<std::size_t>(width) * static_cast<std::size_t>(height)];
    if (!pixels_) {
        return false;
    }
    width_ = width;
    height_ = height;
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * static_cast<std::size_t>(height); ++i) {
        pixels_[i] = fill;
    }
    return true;
}

bool Image::load(const char* path) {
    reset();
    std::size_t size = 0;
    unsigned char* encoded = read_file(path, &size);
    if (!encoded) {
        return false;
    }
    const bool ok = load_memory(encoded, size);
    delete[] encoded;
    return ok;
}

bool Image::load_memory(const void* data, std::size_t size) {
    reset();
    if (!data || size == 0 || size > 0x7fffffff) {
        return false;
    }
    int width = 0;
    int height = 0;
    int components = 0;
    unsigned char* rgba = stbi_load_from_memory(static_cast<const unsigned char*>(data), static_cast<int>(size), &width,
                                                &height, &components, 4);
    if (!rgba || width <= 0 || height <= 0) {
        if (rgba) {
            stbi_image_free(rgba);
        }
        return false;
    }
    if (!create(width, height)) {
        stbi_image_free(rgba);
        return false;
    }
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * static_cast<std::size_t>(height); ++i) {
        pixels_[i] = { rgba[i * 4 + 2], rgba[i * 4 + 1], rgba[i * 4], rgba[i * 4 + 3] };
    }
    stbi_image_free(rgba);
    return true;
}

bool Image::load_svg(const char* path, int width, int height) {
    std::size_t size = 0;
    unsigned char* text = read_file(path, &size);
    if (!text || width <= 0 || height <= 0) {
        delete[] text;
        reset();
        return false;
    }
    // Rendered at kScale times the size and averaged down: the renderer
    // strokes a path as one anti-aliased capsule per segment, whose soft
    // edges pile up where segments meet (lumpy curves, dark joints); at 4x
    // those edges are a quarter pixel and vanish in the average, and every
    // edge gets 16 coverage samples.
    //
    // The renderer draws opaque pixels onto a background (it was made for
    // framebuffers), so the drawing is rendered on black and on white: where
    // the two differ the background shows through, which gives the alpha,
    // and the render on black is the colour times that alpha (premultiplied,
    // which is what is averaged).
    constexpr int kScale = 4;
    const int bigWidth = width * kScale;
    const int bigHeight = height * kScale;
    const std::size_t bigCount = static_cast<std::size_t>(bigWidth) * static_cast<std::size_t>(bigHeight);
    std::uint32_t* onBlack = new (std::nothrow) std::uint32_t[bigCount];
    std::uint32_t* onWhite = new (std::nothrow) std::uint32_t[bigCount];
    bool ok = onBlack && onWhite && create(width, height);
    std::SvgRenderer::RenderOptions options = std::SvgRenderer::default_options();
    options.x = 0;
    options.y = 0;
    options.width = bigWidth;
    options.height = bigHeight;
    options.clear = true;
    if (ok) {
        options.clearColor = 0;
        ok = std::SvgRenderer::render(reinterpret_cast<const char*>(text), size, { onBlack, bigWidth, bigHeight, bigWidth },
                                      options);
    }
    if (ok) {
        options.clearColor = 0x00FFFFFFU;
        ok = std::SvgRenderer::render(reinterpret_cast<const char*>(text), size, { onWhite, bigWidth, bigHeight, bigWidth },
                                      options);
    }
    for (int y = 0; ok && y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sumA = 0;
            int sumB = 0;
            int sumG = 0;
            int sumR = 0;
            for (int sy = 0; sy < kScale; ++sy) {
                const std::size_t row = static_cast<std::size_t>(y * kScale + sy) * bigWidth;
                for (int sx = 0; sx < kScale; ++sx) {
                    const std::size_t at = row + static_cast<std::size_t>(x * kScale + sx);
                    const Color black = Color::from_word(onBlack[at]);
                    const Color white = Color::from_word(onWhite[at]);
                    int alpha = 255 - (static_cast<int>(white.g) - static_cast<int>(black.g));
                    alpha = alpha < 0 ? 0 : alpha > 255 ? 255 : alpha;
                    sumA += alpha;
                    sumB += black.b;   // on black: already colour x alpha
                    sumG += black.g;
                    sumR += black.r;
                }
            }
            constexpr int kSamples = kScale * kScale;
            const int alpha = (sumA + kSamples / 2) / kSamples;
            Color& pixel = pixels_[static_cast<std::size_t>(y) * width + x];
            if (alpha == 0) {
                pixel = kTransparent;
                continue;
            }
            // Back from premultiplied.
            const auto unblend = [&](int sum) {
                const int value = (sum * 255 / kSamples + alpha / 2) / alpha;
                return static_cast<std::uint8_t>(value > 255 ? 255 : value);
            };
            pixel = { unblend(sumB), unblend(sumG), unblend(sumR), static_cast<std::uint8_t>(alpha) };
        }
    }
    delete[] onBlack;
    delete[] onWhite;
    delete[] text;
    if (!ok) {
        reset();
    }
    return ok;
}

void Image::tint(Color color) {
    const std::size_t count = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    for (std::size_t i = 0; i < count; ++i) {
        pixels_[i] = { color.b, color.g, color.r, pixels_[i].a };
    }
}

bool Image::resize(int width, int height) {
    if (!pixels_ || width <= 0 || height <= 0) {
        return false;
    }
    if (width == width_ && height == height_) {
        return true;
    }
    Color* resized = new (std::nothrow) Color[static_cast<std::size_t>(width) * static_cast<std::size_t>(height)];
    if (!resized) {
        return false;
    }
    if (!std::Resizer::resize(reinterpret_cast<const std::Resizer::RGBA*>(pixels_), width_, height_,
                              reinterpret_cast<std::Resizer::RGBA*>(resized), width, height, width)) {
        delete[] resized;
        return false;
    }
    delete[] pixels_;
    pixels_ = resized;
    width_ = width;
    height_ = height;
    return true;
}

bool Image::scaled_from(const Image& source, int width, int height) {
    if (!source.valid() || !create(width, height)) {
        return false;
    }
    if (!std::Resizer::resize(reinterpret_cast<const std::Resizer::RGBA*>(source.pixels()), source.width(),
                              source.height(), reinterpret_cast<std::Resizer::RGBA*>(pixels_), width, height, width)) {
        reset();
        return false;
    }
    return true;
}

Canvas Image::canvas() {
    return Canvas(reinterpret_cast<std::uint32_t*>(pixels_), width_, height_, width_);
}

}  // namespace ui
