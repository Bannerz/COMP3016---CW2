#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <GL/glew.h>
#include <assimp/scene.h>
#include "WebPTexture.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

// Decode WebP textures with libwebp and other compressed images with Windows Imaging Component.
class MapTextures {
public:
    struct SharedImages {
        std::string directory;
        std::map<std::string, std::string> names;
        std::map<std::tuple<std::string, GLenum, GLenum>, GLuint> uploaded;
    };

private:
    using Factory = Microsoft::WRL::ComPtr<IWICImagingFactory>;
    Factory factory;
    HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::map<std::tuple<unsigned, GLenum, GLenum>, GLuint> cache;
    SharedImages* shared = nullptr;

    static void check(HRESULT result, const char* operation)
    {
        if (FAILED(result)) throw std::runtime_error(operation);
    }

    static GLenum wrapMode(aiTextureMapMode mode)
    {
        if (mode == aiTextureMapMode_Mirror) return GL_MIRRORED_REPEAT;
        if (mode == aiTextureMapMode_Clamp || mode == aiTextureMapMode_Decal) {
            return GL_CLAMP_TO_EDGE;
        }
        return GL_REPEAT;
    }

    void ensureFactory()
    {
        if (!factory) {
            check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(factory.GetAddressOf())), "create Windows image decoder");
        }
    }

    GLuint upload(const aiTexture& image, GLenum wrapS, GLenum wrapT)
    {
        if (image.mHeight != 0 || image.mWidth == 0) {
            throw std::runtime_error("expected a compressed embedded image");
        }
        int width = 0, height = 0;
        if (WebPGetInfo(reinterpret_cast<const std::uint8_t*>(image.pcData), image.mWidth,
                &width, &height)) {
            return WebPTextures::loadEncoded(reinterpret_cast<const std::uint8_t*>(image.pcData),
                image.mWidth, width, height, image.mFilename.C_Str(), wrapS, wrapT);
        }

        ensureFactory();

        using Microsoft::WRL::ComPtr;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        check(factory->CreateStream(stream.GetAddressOf()), "create image stream");
        check(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(image.pcData),
            image.mWidth), "read embedded image");
        check(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad,
            decoder.GetAddressOf()), "decode embedded image");
        check(decoder->GetFrame(0, frame.GetAddressOf()), "read image frame");
        GUID container{};
        const bool opaque = SUCCEEDED(decoder->GetContainerFormat(&container))
            && IsEqualGUID(container, GUID_ContainerFormatJpeg);
        return uploadFrame(frame.Get(), wrapS, wrapT, opaque);
    }

    GLuint uploadFrame(IWICBitmapFrameDecode* frame, GLenum wrapS, GLenum wrapT, bool opaque = false,
        bool premultipliedUi = false)
    {
        Microsoft::WRL::ComPtr<IWICFormatConverter> rgba;
        check(factory->CreateFormatConverter(rgba.GetAddressOf()), "create RGBA converter");
        check(rgba->Initialize(frame, premultipliedUi ? GUID_WICPixelFormat32bppPRGBA : GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom),
            "convert image to RGBA");
        UINT width = 0, height = 0;
        check(rgba->GetSize(&width, &height), "read image dimensions");
        GLint gpuLimit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &gpuLimit);
        const auto byteCount = std::uint64_t(width) * height * 4;
        if (!width || !height || width > unsigned(gpuLimit) || height > unsigned(gpuLimit) ||
            byteCount > (std::numeric_limits<UINT>::max)()) {
            throw std::runtime_error("image exceeds supported dimensions");
        }
        std::vector<BYTE> pixels(static_cast<std::size_t>(byteCount));
        check(rgba->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()),
            pixels.data()), "read image pixels");

        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        // Request GPU compression for the opaque 4K atlases. Other assets can
        // still carry alpha for cutouts and the HUD.
        const GLint format = premultipliedUi ? GL_RGBA8 : opaque && width >= 4096 && height >= 4096
            ? GL_COMPRESSED_SRGB : GL_SRGB8_ALPHA8;
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height,
            0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
        if (GLEW_EXT_texture_filter_anisotropic) {
            GLfloat limit = 1.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &limit);
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                limit < 8.0f ? limit : 8.0f);
        }
        if (glGetError() != GL_NO_ERROR) {
            glDeleteTextures(1, &texture);
            throw std::runtime_error("upload image to OpenGL");
        }
        return texture;
    }

    GLuint load(const aiScene& scene, unsigned index, GLenum wrapS, GLenum wrapT,
        std::vector<GLuint>& owned)
    {
        const auto key = std::make_tuple(index, wrapS, wrapT);
        auto entry = cache.emplace(key, 0);
        if (!entry.second) return entry.first->second;

        const auto& image = *scene.mTextures[index];
        try {
            const auto texture = upload(image, wrapS, wrapT);
            owned.push_back(texture);
            entry.first->second = texture;
            return texture;
        }
        catch (const std::runtime_error& error) {
            std::fprintf(stderr, "Map texture %s: %s\n", image.mFilename.C_Str(), error.what());
            return 0;
        }
    }

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> openImage(const wchar_t* path)
    {
        ensureFactory();
        Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
        check(factory->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()), "open image");
        check(decoder->GetFrame(0, frame.GetAddressOf()), "read image frame");
        return frame;
    }

    GLuint sharedImage(const std::string& relative, GLenum wrapS, GLenum wrapT, std::vector<GLuint>& owned)
    {
        if (!shared || relative.find("..") != std::string::npos) return 0;
        if (shared->directory == "assets") {
            if (relative.size() != 76 || relative.compare(0, 7, "shared/") != 0 ||
                relative.compare(71, 5, ".webp") != 0 ||
                relative.find_first_not_of("0123456789abcdef", 7) != 71) return 0;
        } else if (relative.compare(0, 9, "textures/") != 0) return 0;
        auto item = shared->uploaded.emplace(std::make_tuple(relative, wrapS, wrapT), 0);
        if (!item.second) return item.first->second;
        const auto path = shared->directory + "/" + relative;
        auto webpRelative = relative;
        const auto extension = webpRelative.rfind('.');
        if (extension != std::string::npos) webpRelative.replace(extension, std::string::npos, ".webp");
        const auto webpPath = shared->directory + "/" + webpRelative;
        if (std::ifstream(webpPath, std::ios::binary).good()) {
            int width = 0, height = 0;
            const bool opaque = relative.size() > 4 && relative.compare(relative.size() - 4, 4, ".jpg") == 0;
            const GLuint texture = WebPTextures::load(webpPath.c_str(), width, height,
                wrapS, wrapT, opaque);
            if (texture) {
                owned.push_back(texture);
                item.first->second = texture;
            }
            return texture;
        }
        const std::wstring wide(path.begin(), path.end());
        try {
            auto frame = openImage(wide.c_str());
            const bool opaque = relative.size() > 4 && relative.compare(relative.size() - 4, 4, ".jpg") == 0;
            const GLuint texture = uploadFrame(frame.Get(), wrapS, wrapT, opaque);
            owned.push_back(texture);
            item.first->second = texture;
            return texture;
        } catch (const std::exception& error) {
            std::fprintf(stderr, "World texture %s: %s\n", path.c_str(), error.what());
            return 0;
        }
    }

public:
    struct DensityImage {
        UINT width = 0, height = 0;
        std::vector<BYTE> pixels;
    };

    DensityImage loadDensityPng(const wchar_t* path)
    {
        try {
            auto frame = openImage(path);
            Microsoft::WRL::ComPtr<IWICFormatConverter> gray;
            check(factory->CreateFormatConverter(gray.GetAddressOf()), "create grayscale converter");
            check(gray->Initialize(frame.Get(), GUID_WICPixelFormat8bppGray,
                WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom),
                "convert density mask to grayscale");

            DensityImage image;
            check(gray->GetSize(&image.width, &image.height), "read density mask dimensions");
            if (!image.width || !image.height || image.width > 4096 || image.height > 4096) {
                throw std::runtime_error("density mask exceeds supported dimensions");
            }
            image.pixels.resize(std::size_t(image.width) * image.height);
            check(gray->CopyPixels(nullptr, image.width, static_cast<UINT>(image.pixels.size()),
                image.pixels.data()), "read density mask pixels");
            return image;
        }
        catch (const std::exception& error) {
            std::fprintf(stderr, "Grass density mask failed: %s\n", error.what());
            return {};
        }
    }

    GLuint loadPng(const wchar_t* path, bool opaque = false)
    {
        return loadImage(path, opaque);
    }

    GLuint loadImage(const wchar_t* path, bool opaque = false, bool premultipliedUi = false)
    {
        const std::wstring extension = [&] {
            std::wstring value(path);
            const auto dot = value.find_last_of(L'.');
            if (dot != std::wstring::npos) value = value.substr(dot);
            return value;
        }();
        if (extension == L".webp" || extension == L".WEBP") {
            const auto utf8 = std::filesystem::path(path).u8string();
            int width = 0, height = 0;
            return WebPTextures::load(utf8.c_str(), width, height,
                GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, opaque, premultipliedUi);
        }
        try {
            auto frame = openImage(path);
            return uploadFrame(frame.Get(), GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE, opaque, premultipliedUi);
        }
        catch (const std::exception& error) {
            std::fprintf(stderr, "Image texture failed: %s\n", error.what());
            return 0;
        }
    }

    explicit MapTextures(SharedImages* worldImages = nullptr) : shared(worldImages) {}
    MapTextures(const MapTextures&) = delete;
    MapTextures& operator=(const MapTextures&) = delete;

    ~MapTextures()
    {
        factory.Reset();
        if (SUCCEEDED(apartment)) CoUninitialize();
    }

    GLuint authored(const aiScene& scene, const aiMesh& mesh, unsigned& uvChannel,
        std::vector<GLuint>& owned)
    {
        const auto& material = *scene.mMaterials[mesh.mMaterialIndex];
        aiString path;
        aiTextureMapMode wrap[2] = {aiTextureMapMode_Wrap, aiTextureMapMode_Wrap};
        if (material.GetTexture(aiTextureType_BASE_COLOR, 0, &path, nullptr,
                &uvChannel, nullptr, nullptr, wrap) != AI_SUCCESS ||
            !mesh.HasTextureCoords(uvChannel)) {
            return 0;
        }
        const auto image = scene.GetEmbeddedTextureAndIndex(path.C_Str());
        if (!image.first) {
            if (shared) {
                std::string relative = path.C_Str();
                // Standalone GLBs use standard relative URIs, one or two levels below assets.
                if (shared->directory == "assets") {
                    for (auto& ch : relative) if (ch == '\\') ch = '/';
                    if (relative.compare(0, 6, "../../") == 0) relative.erase(0, 6);
                    else if (relative.compare(0, 3, "../") == 0) relative.erase(0, 3);
                }
                return sharedImage(relative, wrapMode(wrap[0]), wrapMode(wrap[1]), owned);
            }
            std::fprintf(stderr, "Map texture missing from GLB: %s\n", path.C_Str());
            return 0;
        }
        return load(scene, static_cast<unsigned>(image.second),
            wrapMode(wrap[0]), wrapMode(wrap[1]), owned);
    }

    GLuint projected(const aiScene& scene, const char* imageName, std::vector<GLuint>& owned)
    {
        for (unsigned i = 0; i < scene.mNumTextures; ++i) {
            if (scene.mTextures[i]->mFilename == aiString(imageName)) {
                return load(scene, i, GL_REPEAT, GL_REPEAT, owned);
            }
        }
        if (shared) {
            const auto name = shared->names.find(imageName);
            if (name != shared->names.end()) return sharedImage(name->second, GL_REPEAT, GL_REPEAT, owned);
        }
        return 0;
    }
};
