#pragma once

#include <GL/glew.h>
#include <SDL3/SDL.h>
#include <webp/decode.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>

#pragma comment(lib, "libwebpdecoder.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace WebPTextures {
	inline GLuint loadEncoded(const std::uint8_t* bytes, std::size_t encodedSize,
		int& width, int& height, const char* source,
		GLenum wrapS = GL_CLAMP_TO_EDGE, GLenum wrapT = GL_CLAMP_TO_EDGE, bool opaque = false,
		bool premultipliedUi = false)
	{
		WebPBitstreamFeatures features{};
		if (!bytes || WebPGetFeatures(bytes, encodedSize, &features) != VP8_STATUS_OK) {
			std::fprintf(stderr, "Invalid WebP image: %s\n", source);
			return 0;
		}
		width = features.width;
		height = features.height;
		opaque = opaque || !features.has_alpha;
		GLint maxTextureSize = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
		if (width <= 0 || height <= 0 || width > maxTextureSize || height > maxTextureSize) {
			std::fprintf(stderr, "WebP image exceeds texture limits: %s\n", source);
			return 0;
		}

		std::unique_ptr<std::uint8_t, decltype(&WebPFree)> pixels(
			WebPDecodeRGBA(bytes, encodedSize, &width, &height), WebPFree);
		if (!pixels) {
			std::fprintf(stderr, "Could not decode WebP image: %s\n", source);
			return 0;
		}

		GLuint texture = 0;
		glGenTextures(1, &texture);
		if (!texture) {
			std::fprintf(stderr, "Could not allocate WebP texture: %s\n", source);
			return 0;
		}
		glBindTexture(GL_TEXTURE_2D, texture);
		// The UI blends in display space. Weight RGB before filtering and
		// keep it in that space through mip generation and sampling.
		if (premultipliedUi && features.has_alpha) {
			auto* p = pixels.get();
			for (std::size_t n = std::size_t(width) * height; n; --n, p += 4)
				for (int c = 0; c < 3; ++c)
					p[c] = std::uint8_t((p[c] * p[3] + 127) / 255);
		}
		const GLint format = premultipliedUi ? GL_RGBA8 : opaque && width >= 4096 && height >= 4096
			? GL_COMPRESSED_SRGB : GL_SRGB8_ALPHA8;
		glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0,
			GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glGenerateMipmap(GL_TEXTURE_2D);
		if (glGetError() != GL_NO_ERROR) {
			glDeleteTextures(1, &texture);
			std::fprintf(stderr, "Could not upload WebP image: %s\n", source);
			return 0;
		}
		return texture;
	}

	inline GLuint load(const char* path, int& width, int& height,
		GLenum wrapS = GL_CLAMP_TO_EDGE, GLenum wrapT = GL_CLAMP_TO_EDGE, bool opaque = false,
		bool premultipliedUi = false)
	{
		std::size_t encodedSize = 0;
		std::unique_ptr<void, decltype(&SDL_free)> encoded(
			SDL_LoadFile(path, &encodedSize), SDL_free);
		if (!encoded) {
			std::fprintf(stderr, "Could not read WebP image %s: %s\n", path, SDL_GetError());
			return 0;
		}
		return loadEncoded(static_cast<const std::uint8_t*>(encoded.get()), encodedSize,
			width, height, path, wrapS, wrapT, opaque, premultipliedUi);
	}
}
