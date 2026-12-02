add_library(QuasarEngine STATIC)
add_library(Quasar::Engine ALIAS QuasarEngine)

target_sources(QuasarEngine
    PRIVATE
        src/Version.cpp
        src/asset/AssetHandle.cpp
        src/asset/AssetManager.cpp
        src/asset/AssetRegistry.cpp
        src/asset/MaterialDescription.cpp
        src/asset/ModelAssets.cpp
        src/asset/ModelAssets.h
        src/asset/ModelImporter.cpp
        src/asset/ModelImporter.h
        src/core/Application.cpp
        src/core/LayerStack.cpp
        src/core/UUID.cpp
        src/core/Window.cpp
        src/imgui/ImGuiBackend.cpp
        src/imgui/ImGuiBackend.h
        src/imgui/ImGuiLayer.cpp
        src/imgui/GraphicsSettings.cpp
        src/imgui/ImGuiTheme.cpp
        src/imgui/PerformanceMonitor.cpp
        src/input/Gamepads.cpp
        src/input/Input.cpp
        src/input/SdlGamepadBackend.cpp
        src/input/SdlGamepadBackend.h
        src/io/EngineResources.cpp
        src/io/ExecutableDirectory.cpp
        src/io/ExecutableDirectory.h
        src/io/File.cpp
        src/io/FileDialog.cpp
        src/io/Path.cpp
        src/io/SdlFileDialogBackend.cpp
        src/io/SdlFileDialogBackend.h
        src/io/UserDataDirectory.cpp
        src/io/UserFolders.cpp
        src/io/YamlFile.cpp
        src/io/YamlFile.h
        src/log/Log.cpp
        src/log/MemoryLogSink.cpp
        src/localization/Localization.cpp
        src/localization/TextLayout.cpp
        src/platform/opengl/OpenGLBuffer.cpp
        src/platform/opengl/OpenGLBuffer.h
        src/platform/opengl/OpenGLContext.cpp
        src/platform/opengl/OpenGLDevice.cpp
        src/platform/opengl/OpenGLDevice.h
        src/platform/opengl/OpenGLFrameMemory.cpp
        src/platform/opengl/OpenGLFrameMemory.h
        src/platform/opengl/OpenGLFramebuffer.cpp
        src/platform/opengl/OpenGLFramebuffer.h
        src/platform/opengl/OpenGLPipeline.cpp
        src/platform/opengl/OpenGLPipeline.h
        src/platform/opengl/OpenGLShader.cpp
        src/platform/opengl/OpenGLShader.h
        src/platform/opengl/OpenGLState.cpp
        src/platform/opengl/OpenGLState.h
        src/platform/opengl/OpenGLTexture.cpp
        src/platform/opengl/OpenGLTexture.h
        src/platform/opengl/OpenGLTimestampQuery.cpp
        src/platform/opengl/OpenGLTimestampQuery.h
        src/platform/opengl/OpenGLVertexArray.cpp
        src/platform/opengl/OpenGLVertexArray.h
        src/platform/opengl/OpenGLImGuiBackend.cpp
        src/platform/opengl/OpenGLImGuiBackend.h
        src/renderer/api/Buffer.cpp
        src/renderer/api/Framebuffer.cpp
        src/renderer/api/GraphicsContext.cpp
        src/renderer/api/GraphicsContextFactory.cpp
        src/renderer/api/GraphicsContextFactory.h
        src/renderer/api/Pipeline.cpp
        src/renderer/api/Shader.cpp
        src/renderer/api/Texture.cpp
        src/renderer/api/UniformBlockLayout.cpp
        src/renderer/api/VertexArray.cpp
        src/renderer/api/VertexLayout.cpp
        src/renderer/BoundingBox.cpp
        src/renderer/Camera.cpp
        src/renderer/Color.cpp
        src/renderer/effects/AmbientOcclusion.cpp
        src/renderer/effects/AutoExposure.cpp
        src/renderer/effects/Bloom.cpp
        src/renderer/effects/FullscreenPass.cpp
        src/renderer/effects/PostProcessing.cpp
        src/renderer/effects/ToneMapper.cpp
        src/renderer/EngineShaders.cpp
        src/renderer/FrameProfiler.cpp
        src/renderer/Frustum.cpp
        src/renderer/Image.cpp
        src/renderer/lighting/Environment.cpp
        src/renderer/lighting/FogHistory.cpp
        src/renderer/lighting/FogVolume.cpp
        src/renderer/lighting/FogVolume.h
        src/renderer/lighting/IrradianceVolume.cpp
        src/renderer/lighting/LightClusters.cpp
        src/renderer/lighting/LightClusters.h
        src/renderer/lighting/LightValues.h
        src/renderer/lighting/LightsBuffer.cpp
        src/renderer/lighting/LightsBuffer.h
        src/renderer/lighting/Panorama.cpp
        src/renderer/lighting/ReflectionProbes.cpp
        src/renderer/lighting/Shadows.cpp
        src/renderer/lighting/SphericalHarmonics.cpp
        src/renderer/material/Material.cpp
        src/renderer/material/PbrTextureFiles.cpp
        src/renderer/material/PipelineLibrary.cpp
        src/renderer/mesh/Mesh.cpp
        src/renderer/mesh/Primitives.cpp
        src/renderer/OcclusionCulling.cpp
        src/renderer/Renderer.cpp
        src/scene/Entity.cpp
        src/scene/FlyCameraController.cpp
        src/scene/ModelEntities.cpp
        src/scene/Scene.cpp
        src/scene/SceneRenderer.cpp
        src/scene/components/TransformComponent.cpp
        src/time/ScopedTimer.cpp
        src/time/Timer.cpp
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/quasar/Version.h
            include/quasar/asset/AssetHandle.h
            include/quasar/asset/AssetManager.h
            include/quasar/asset/AssetRegistry.h
            include/quasar/asset/MaterialDescription.h
            include/quasar/asset/Model.h
            include/quasar/core/Application.h
            include/quasar/core/Base.h
            include/quasar/core/EntryPoint.h
            include/quasar/core/Layer.h
            include/quasar/core/LayerStack.h
            include/quasar/core/PlatformDetection.h
            include/quasar/core/UUID.h
            include/quasar/core/Window.h
            include/quasar/events/Event.h
            include/quasar/events/EventDispatcher.h
            include/quasar/events/GamepadEvent.h
            include/quasar/events/KeyEvent.h
            include/quasar/events/MouseEvent.h
            include/quasar/events/WindowEvent.h
            include/quasar/imgui/GraphicsSettings.h
            include/quasar/imgui/ImGuiLayer.h
            include/quasar/imgui/ImGuiTheme.h
            include/quasar/imgui/PerformanceMonitor.h
            include/quasar/input/GamepadBackend.h
            include/quasar/input/GamepadCodes.h
            include/quasar/input/GamepadState.h
            include/quasar/input/Gamepads.h
            include/quasar/input/Input.h
            include/quasar/input/KeyCodes.h
            include/quasar/input/MouseCodes.h
            include/quasar/io/EngineResources.h
            include/quasar/io/File.h
            include/quasar/io/FileDialog.h
            include/quasar/io/Path.h
            include/quasar/io/UserDataDirectory.h
            include/quasar/io/UserFolders.h
            include/quasar/log/Log.h
            include/quasar/log/MemoryLogSink.h
            include/quasar/localization/Localization.h
            include/quasar/localization/TextLayout.h
            include/quasar/platform/opengl/OpenGLContext.h
            include/quasar/renderer/api/Buffer.h
            include/quasar/renderer/api/Framebuffer.h
            include/quasar/renderer/api/GraphicsAPI.h
            include/quasar/renderer/api/GraphicsContext.h
            include/quasar/renderer/api/Pipeline.h
            include/quasar/renderer/api/RenderStatistics.h
            include/quasar/renderer/api/Shader.h
            include/quasar/renderer/api/Texture.h
            include/quasar/renderer/api/TimestampQuery.h
            include/quasar/renderer/api/UniformBlockLayout.h
            include/quasar/renderer/api/VertexArray.h
            include/quasar/renderer/api/VertexLayout.h
            include/quasar/renderer/BoundingBox.h
            include/quasar/renderer/Camera.h
            include/quasar/renderer/Color.h
            include/quasar/renderer/effects/AmbientOcclusion.h
            include/quasar/renderer/effects/AutoExposure.h
            include/quasar/renderer/effects/Bloom.h
            include/quasar/renderer/effects/FullscreenPass.h
            include/quasar/renderer/effects/PostProcessing.h
            include/quasar/renderer/effects/ToneMapper.h
            include/quasar/renderer/EngineShaders.h
            include/quasar/renderer/FrameProfiler.h
            include/quasar/renderer/Frustum.h
            include/quasar/renderer/Image.h
            include/quasar/renderer/lighting/Environment.h
            include/quasar/renderer/lighting/Fog.h
            include/quasar/renderer/lighting/FogHistory.h
            include/quasar/renderer/lighting/IrradianceVolume.h
            include/quasar/renderer/lighting/Lights.h
            include/quasar/renderer/lighting/Panorama.h
            include/quasar/renderer/lighting/ReflectionProbes.h
            include/quasar/renderer/lighting/Shadows.h
            include/quasar/renderer/lighting/SphericalHarmonics.h
            include/quasar/renderer/material/Material.h
            include/quasar/renderer/material/PbrTextureFiles.h
            include/quasar/renderer/material/PipelineLibrary.h
            include/quasar/renderer/mesh/Mesh.h
            include/quasar/renderer/mesh/Primitives.h
            include/quasar/renderer/OcclusionCulling.h
            include/quasar/renderer/Renderer.h
            include/quasar/renderer/ShaderBindings.h
            include/quasar/scene/Entity.h
            include/quasar/scene/FlyCameraController.h
            include/quasar/scene/ModelEntities.h
            include/quasar/scene/Scene.h
            include/quasar/scene/SceneRenderer.h
            include/quasar/scene/components/CameraComponent.h
            include/quasar/scene/components/DirectionalLightComponent.h
            include/quasar/scene/components/FogComponent.h
            include/quasar/scene/components/IdComponent.h
            include/quasar/scene/components/IrradianceVolumeComponent.h
            include/quasar/scene/components/MeshRendererComponent.h
            include/quasar/scene/components/NameComponent.h
            include/quasar/scene/components/PointLightComponent.h
            include/quasar/scene/components/ReflectionProbeComponent.h
            include/quasar/scene/components/RelationshipComponent.h
            include/quasar/scene/components/SpotLightComponent.h
            include/quasar/scene/components/TransformComponent.h
            include/quasar/time/ScopedTimer.h
            include/quasar/time/Timer.h
            include/quasar/time/Timestep.h
)

add_custom_target(QuasarEngineResources
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/resources/engine"
    VERBATIM
)
set_target_properties(QuasarEngineResources PROPERTIES FOLDER "Engine")
add_dependencies(QuasarEngine QuasarEngineResources)

add_library(QuasarEntryPoint STATIC src/core/EntryPoint.cpp)
add_library(Quasar::EntryPoint ALIAS QuasarEntryPoint)
target_link_libraries(QuasarEntryPoint PUBLIC Quasar::Engine PRIVATE Quasar::CompileOptions)
set_target_properties(QuasarEntryPoint PROPERTIES FOLDER "Engine")

if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "QuasarEngine only supports Windows and Linux.")
endif()

target_include_directories(QuasarEngine PRIVATE src)

target_link_libraries(QuasarEngine
    PUBLIC
        glm::glm
        spdlog::spdlog
        imgui::imgui
        EnTT::EnTT
    PRIVATE
        Quasar::CompileOptions
        SDL3::SDL3
        glad::glad
        stb::image
        yaml-cpp::yaml-cpp
        SheenBidi::SheenBidi
        assimp::assimp
)

target_compile_definitions(QuasarEngine PRIVATE
    QUASAR_VERSION="${PROJECT_VERSION}"
)

set_target_properties(QuasarEngine PROPERTIES FOLDER "Engine")

get_target_property(QUASAR_ENGINE_SOURCES QuasarEngine SOURCES)
get_target_property(QUASAR_ENGINE_HEADERS QuasarEngine HEADER_SET)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${QUASAR_ENGINE_SOURCES} ${QUASAR_ENGINE_HEADERS})
