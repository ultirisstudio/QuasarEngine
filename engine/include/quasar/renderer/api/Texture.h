#pragma once

/// \file
/// \brief 2D textures: images that the shaders read, such as the colors of a material or a sprite.
/// \author Kurogenshi
/// \date 2026-11-18

#include <quasar/core/Base.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Quasar
{
    class GraphicsContext;

    /// @brief Format of the pixels of a texture.
    enum class TextureFormat : std::uint8_t
    {
        R8,      ///< One channel of 8 bits, for example a mask. The shaders read it in the red channel.
        Rgba8,   ///< Red, green, blue and alpha, with 8 bits each, read as they are stored.
        Srgba8,  ///< Like Rgba8, but the shaders read red, green and blue converted from sRGB to linear values, as the
                 ///< lighting needs for the colors painted in an image file.
        Rgba16F, ///< Red, green, blue and alpha, with a 16-bit float each, for values above 1 such as HDR images.
        R32F     ///< One channel of a 32-bit float, for exact values such as depths. The shaders read it in the red channel.
    };

    /// @brief Returns the size of one pixel in the data that fills a texture of this format, in bytes: 1 for R8, 4 for
    /// Rgba8, Srgba8 and R32F, and 16 for Rgba16F, whose pixels are given as four 32-bit floats.
    std::uint32_t GetTexturePixelSize(TextureFormat format);

    /// @brief The textures of 1 x 1 pixel that a GraphicsContext makes, for example for a material texture that is not
    /// set. See GraphicsContext::GetDefaultTexture().
    enum class DefaultTexture : std::uint8_t
    {
        White,     ///< White, in TextureFormat::Srgba8: a color or a mask that changes nothing.
        FlatNormal ///< The normal (0, 0, 1) of a normal map, in TextureFormat::Rgba8: the surface keeps its normal.
    };

    /// @brief How a texture is read between its pixels.
    enum class TextureFilter : std::uint8_t
    {
        Nearest, ///< The closest pixel, for pixel art.
        Linear   ///< A blend of the closest pixels, and of the closest mipmaps, for smooth images.
    };

    /// @brief How a texture is read outside of the texture coordinates 0 to 1.
    enum class TextureWrap : std::uint8_t
    {
        Repeat,         ///< The image repeats.
        MirroredRepeat, ///< The image repeats, mirrored every other time.
        ClampToEdge     ///< The pixels of the edges continue.
    };

    /// @brief Settings of a texture.
    struct TextureSpecification
    {
        std::uint32_t Width = 1;  ///< The width, in pixels.
        std::uint32_t Height = 1; ///< The height, in pixels.
        /// The format of the pixels: Srgba8 for colors, the default, or Rgba8 for data that the shaders read as they are
        /// stored, such as a normal map or a mask.
        TextureFormat Format = TextureFormat::Srgba8;
        TextureFilter Filter = TextureFilter::Linear; ///< How the texture is read between its pixels.
        TextureWrap Wrap = TextureWrap::Repeat;       ///< How the texture is read outside of the coordinates 0 to 1.
        bool Mipmaps = true;                          ///< Keeps smaller copies of the image, which avoid flickering when the texture is far.

        /// How many samples a read takes along the direction in which the texture is seen at a grazing angle, such as a
        /// ground far away, so that it stays sharp without flickering. It goes from 1, for none, to
        /// GraphicsContext::GetMaxAnisotropy(), to which a higher value is lowered. It is used only with
        /// TextureFilter::Linear and mipmaps.
        float Anisotropy = 16.0f;
    };

    /// @brief An image that the shaders read with a `sampler2D`.
    ///
    /// A texture is created with GraphicsContext::CreateTexture2D(), for example from an Image. Its first row of
    /// pixels is the top of the image, at the texture coordinate v = 0, as in glTF and Vulkan, so the images of files
    /// are never flipped. Its size and format never change: SetData() replaces all its pixels.
    class Texture2D
    {
    public:
        virtual ~Texture2D() = default;

        Texture2D(const Texture2D&) = delete;
        Texture2D& operator=(const Texture2D&) = delete;
        Texture2D(Texture2D&&) = delete;
        Texture2D& operator=(Texture2D&&) = delete;

        /// @brief Returns true if a texture can be created from the specification, whatever the graphics API. Its size
        /// must not be 0. The reason a specification is refused is logged as an engine error.
        static bool IsValid(const TextureSpecification& specification);

        /// @brief Reads the image of a PNG, JPEG, BMP or TGA file, then creates a texture with it. See Image::FromFile()
        /// and GraphicsContext::CreateTexture2D().
        /// @param context The context that creates the texture.
        /// @param file The file.
        /// @param settings The settings of the texture, whose size is replaced by the size of the image. Its format must
        /// be TextureFormat::Srgba8, the default, for an image of colors, or TextureFormat::Rgba8 for an image of
        /// data. See TextureSpecification::Format.
        /// @return The texture, or nullptr if the file cannot be decoded or if the texture cannot be created. The reason
        /// is logged as an engine error.
        [[nodiscard]] static Scope<Texture2D> Load(GraphicsContext& context, const std::filesystem::path& file, TextureSpecification settings = {});

        /// @brief Replaces all the pixels, and updates the mipmaps.
        /// @param pixels Width * Height pixels of GetTexturePixelSize() bytes, from the top row. Data of another size is
        /// refused with an engine error, and the texture is not changed.
        void SetData(std::span<const std::byte> pixels);

        /// @brief Makes the next draws read the texture from a `layout(binding = N) uniform sampler2D`.
        /// @param slot The N of the sampler. A slot that the graphics API does not have is refused with an engine error.
        virtual void Bind(std::uint32_t slot) = 0;

        /// @brief Makes the next dispatches read and write one level of the texture as a
        /// `layout(binding = N, rgba16f) uniform image2D`, whose format matches the one of the texture, such as `r32f`
        /// for TextureFormat::R32F. The image can be `readonly` or `writeonly`.
        /// @param unit The N of the image. A unit that the graphics API does not have is refused with an engine error.
        /// @param level The level, 0 for the full size. A level that the texture does not have is refused with an engine
        /// error, and so is a texture of format TextureFormat::Srgba8, which the shaders cannot write.
        virtual void BindImage(std::uint32_t unit, std::uint32_t level) = 0;

        /// @brief Reads the pixels of one level back from the graphics card. It waits for the graphics card, so it is
        /// meant for tests and tools, not for each frame.
        /// @param level The level, 0 for the full size.
        /// @return The red, green, blue and alpha of the pixels, from the first row, with 0 for the green and the blue
        /// and 1 for the alpha that the format does not have, or nothing if the texture does not have the level. The
        /// reason is logged as an engine error.
        virtual std::vector<glm::vec4> Read(std::uint32_t level) const = 0;

        /// @brief Returns the texture that ImGui::Image() draws, upright with the default texture coordinates.
        virtual ImTextureID GetImGuiTexture() const = 0;

        /// @brief Returns the specification of the texture.
        const TextureSpecification& GetSpecification() const { return m_Specification; }

        /// @brief Returns the size of all the pixels of the texture, in bytes, which SetData() expects.
        std::size_t GetDataSize() const;

        /// @brief Returns the number of levels: 1 without mipmaps, or one per halving of the larger side down to 1
        /// pixel. Each level is half the size of the previous one, rounded down, and at least 1 pixel.
        std::uint32_t GetLevelCount() const;

    protected:
        /// @brief Keeps the specification, which must be valid. See IsValid().
        explicit Texture2D(const TextureSpecification& specification);

        /// @brief Copies all the pixels into the texture and updates the mipmaps. The data has the right size.
        virtual void Write(std::span<const std::byte> pixels) = 0;

    private:
        TextureSpecification m_Specification;
    };

    /// @brief Returns the direction, of length 1, of the center of a pixel of a face of a cube texture, as described in
    /// TextureCube.
    /// @param face The face, from 0 for +X to 5 for -Z.
    /// @param x The column, from 0 on the left.
    /// @param y The row, from 0 at the top.
    /// @param size The size of the face, in pixels.
    glm::vec3 GetTextureCubeDirection(std::uint32_t face, std::uint32_t x, std::uint32_t y, std::uint32_t size);

    /// @brief Settings of a cube texture.
    struct TextureCubeSpecification
    {
        std::uint32_t Size = 1;                        ///< The width and the height of each face, in pixels.
        TextureFormat Format = TextureFormat::Rgba16F; ///< The format of the pixels, Rgba16F for the light of a sky.
        bool Mipmaps = true;                           ///< Keeps smaller copies of the faces. See TextureCube::GenerateMipmaps().

        /// The number of cubes. Above 1, the texture is an array of cubes, which the shaders read with a
        /// `samplerCubeArray` at `vec4(direction, cube)`, and whose `imageCubeArray` holds the 6 faces of each cube in
        /// turn. A cube is usually filled with TextureCube::CopyFrom().
        std::uint32_t Layers = 1;
    };

    /// @brief An image on the 6 faces of a cube, which the shaders read in a direction with a `samplerCube`, for example
    /// a sky.
    ///
    /// A cube texture is created black with GraphicsContext::CreateTextureCube(), and a compute shader writes its faces,
    /// see BindImage(). It is read with linear filtering, across the edges of its faces. Its faces are, in order, +X,
    /// -X, +Y, -Y, +Z and -Z, as the layers of an `imageCube`. The pixel of column x and row y of a face of size s is in
    /// the direction given, with `u = 2 (x + 0.5) / s - 1` and `v = 2 (y + 0.5) / s - 1`, by `(1, -v, -u)` for +X,
    /// `(-1, -v, u)` for -X, `(u, 1, v)` for +Y, `(u, -1, -v)` for -Y, `(u, -v, 1)` for +Z and `(-u, -v, -1)` for -Z.
    class TextureCube
    {
    public:
        virtual ~TextureCube() = default;

        TextureCube(const TextureCube&) = delete;
        TextureCube& operator=(const TextureCube&) = delete;
        TextureCube(TextureCube&&) = delete;
        TextureCube& operator=(TextureCube&&) = delete;

        /// @brief Returns true if a cube texture can be created from the specification, whatever the graphics API. Its
        /// size and its number of layers must not be 0. The reason a specification is refused is logged as an engine
        /// error.
        static bool IsValid(const TextureCubeSpecification& specification);

        /// @brief Makes the next draws and dispatches read the texture from a `layout(binding = N) uniform samplerCube`,
        /// or `samplerCubeArray` with several TextureCubeSpecification::Layers.
        /// @param slot The N of the sampler. A slot that the graphics API does not have is refused with an engine error.
        virtual void Bind(std::uint32_t slot) = 0;

        /// @brief Makes the next dispatches write the 6 faces of one level of the texture into a
        /// `layout(binding = N, rgba16f) writeonly uniform imageCube`, whose format matches the one of the texture, or
        /// `imageCubeArray` with several TextureCubeSpecification::Layers.
        /// @param unit The N of the image. A unit that the graphics API does not have is refused with an engine error.
        /// @param level The level, 0 for the full size. A level that the texture does not have is refused with an engine
        /// error, and so is a texture of format TextureFormat::Srgba8, which the shaders cannot write.
        virtual void BindImage(std::uint32_t unit, std::uint32_t level) = 0;

        /// @brief Copies all the levels of a cube texture into one cube of this texture, for example to gather the
        /// reflections of several places into one array.
        /// @param source The cube texture, of one layer and of the same size, format and number of levels. Another one is
        /// refused with an engine error, and nothing is copied.
        /// @param layer The cube that receives the copy. A cube that the texture does not have is refused with an engine
        /// error.
        virtual void CopyFrom(const TextureCube& source, std::uint32_t layer) = 0;

        /// @brief Computes the smaller levels from the full size one, once its faces are written. It does nothing
        /// without mipmaps.
        virtual void GenerateMipmaps() = 0;

        /// @brief Reads the pixels of one level back from the graphics card, for example to compute what the faces hold.
        /// It waits for the graphics card, so it is meant for loading, not for each frame.
        /// @param level The level, 0 for the full size.
        /// @return The red, green, blue and alpha of the pixels of the 6 faces one after the other, each face from its
        /// first row, cube after cube, or nothing if the texture does not have the level. The reason is logged as an
        /// engine error.
        virtual std::vector<glm::vec4> Read(std::uint32_t level) const = 0;

        /// @brief Returns the specification of the texture.
        const TextureCubeSpecification& GetSpecification() const { return m_Specification; }

        /// @brief Returns the number of levels: 1 without mipmaps, or one per halving of the size down to 1 pixel.
        std::uint32_t GetLevelCount() const;

    protected:
        /// @brief Keeps the specification, which must be valid. See IsValid().
        explicit TextureCube(const TextureCubeSpecification& specification);

    private:
        TextureCubeSpecification m_Specification;
    };
    /// @brief Settings of a 3D texture.
    struct Texture3DSpecification
    {
        std::uint32_t Width = 1;                       ///< The width, in pixels.
        std::uint32_t Height = 1;                      ///< The height, in pixels.
        std::uint32_t Depth = 1;                       ///< The depth, in pixels.
        TextureFormat Format = TextureFormat::Rgba16F; ///< The format of the pixels, Rgba16F for light.
    };

    /// @brief A block of pixels in 3 dimensions, which a compute shader writes and the shaders read with a `sampler3D`,
    /// for example the fog of a scene seen from a camera.
    ///
    /// A 3D texture is created black with GraphicsContext::CreateTexture3D(), without mipmaps. It is read with linear
    /// filtering between its pixels, and its pixels of the edges continue outside of the coordinates 0 to 1. The
    /// pixel of column x, row y and layer z is at the coordinates `(x + 0.5, y + 0.5, z + 0.5) / size`.
    class Texture3D
    {
    public:
        virtual ~Texture3D() = default;

        Texture3D(const Texture3D&) = delete;
        Texture3D& operator=(const Texture3D&) = delete;
        Texture3D(Texture3D&&) = delete;
        Texture3D& operator=(Texture3D&&) = delete;

        /// @brief Returns true if a 3D texture can be created from the specification, whatever the graphics API. Its
        /// sizes must not be 0. The reason a specification is refused is logged as an engine error.
        static bool IsValid(const Texture3DSpecification& specification);

        /// @brief Makes the next draws and dispatches read the texture from a `layout(binding = N) uniform sampler3D`.
        /// @param slot The N of the sampler. A slot that the graphics API does not have is refused with an engine error.
        virtual void Bind(std::uint32_t slot) = 0;

        /// @brief Makes the next dispatches write the texture into a `layout(binding = N, rgba16f) writeonly uniform
        /// image3D`, whose format matches the one of the texture.
        /// @param unit The N of the image. A unit that the graphics API does not have is refused with an engine error,
        /// and so is a texture of format TextureFormat::Srgba8, which the shaders cannot write.
        virtual void BindImage(std::uint32_t unit) = 0;

        /// @brief Reads the pixels back from the graphics card. It waits for the graphics card, so it is meant for tests
        /// and tools, not for each frame.
        /// @return The red, green, blue and alpha of the pixels, layer after layer, each from its first row.
        virtual std::vector<glm::vec4> Read() const = 0;

        /// @brief Returns the specification of the texture.
        const Texture3DSpecification& GetSpecification() const { return m_Specification; }

    protected:
        /// @brief Keeps the specification, which must be valid. See IsValid().
        explicit Texture3D(const Texture3DSpecification& specification);

    private:
        Texture3DSpecification m_Specification;
    };
}
