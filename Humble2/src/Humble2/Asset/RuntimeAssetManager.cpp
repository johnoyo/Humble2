#include "RuntimeAssetManager.h"

#include "Serialization/Serializer.h"
#include "Serialization/AssetPackSerializer.h"
#include "Project/Project.h"

#include "Scene/RuntimeSceneSerializer.h"
#include "Prefab/RuntimePrefabSerializer.h"

#include "Systems/HierachySystem.h"
#include "Systems/CameraSystem.h"
#include "Systems/AnimationSystem.h"
#include "Systems/RenderingSystem.h"
#include "Systems/SoundSystem.h"
#include "Systems/Physics2dSystem.h"
#include "Systems/Physics3dSystem.h"
#include "Systems/TerrainSystem.h"
#include "Systems/AnimationCurveSystem.h"
#include "Systems/SkeletonPoseSystem.h"

namespace HBL2
{
    void RuntimeAssetManager::Initialize(const AssetManagerSpecification& spec)
    {
        constexpr uint32_t BuiltInShaderAssetCount = 32;
        constexpr uint32_t BuiltInMeshAssetCount = 32;
        constexpr uint32_t BuiltInAssetCount = 64;

        m_Spec = spec;

        m_AssetPool.Initialize(m_Spec.Assets);

        size_t registeredAssetMapBytes = FixedHashMap<UUID, Handle<Asset>>::RequiredBytes(m_Spec.Assets);
        size_t assetPackAssetsMapBytes = FixedHashMap<UUID, AssetPack::AssetInfo>::RequiredBytes(m_Spec.Assets);
        size_t builtInShaderAssetsMap = FixedHashMap<BuiltInShader, Handle<Asset>>::RequiredBytes(BuiltInShaderAssetCount);
        size_t builtInMeshAssetsMap = FixedHashMap<BuiltInMesh, Handle<Asset>>::RequiredBytes(BuiltInMeshAssetCount);

        uint64_t bytes = ArenaLayout::Create()
            .AddRaw(registeredAssetMapBytes, alignof(std::pair<UUID, Handle<Asset>>))
            .AddRaw(builtInShaderAssetsMap, alignof(std::pair<BuiltInShader, Handle<Asset>>))
            .AddRaw(builtInMeshAssetsMap, alignof(std::pair<BuiltInMesh, Handle<Asset>>))
            .Add<Handle<Asset>>(m_Spec.Assets)
            .Add<Handle<Asset>>(BuiltInAssetCount)
            .AddRaw(assetPackAssetsMapBytes, alignof(std::pair<UUID, AssetPack::AssetInfo>))
            .Total();

        m_Reservation = Allocator::Arena.Reserve("AssetManagerPool", bytes);
        m_PoolArena.Initialize(&Allocator::Arena, bytes, m_Reservation);

        m_RegisteredAssetMap = FixedHashMap<UUID, Handle<Asset>>(&m_PoolArena, m_Spec.Assets);
        m_RegisteredAssets = FixedArray<Handle<Asset>>(&m_PoolArena, m_Spec.Assets);

        m_BuiltInShaderAssets = FixedHashMap<BuiltInShader, Handle<Asset>>(&m_PoolArena, BuiltInShaderAssetCount);
        m_BuiltInMeshAssets = FixedHashMap<BuiltInMesh, Handle<Asset>>(&m_PoolArena, BuiltInMeshAssetCount);
        m_BuiltInAssets = FixedArray<Handle<Asset>>(&m_PoolArena, BuiltInAssetCount);

        m_AssetPack.Assets = FixedHashMap<UUID, AssetPack::AssetInfo>(&m_PoolArena, m_Spec.Assets);

        m_AssetPackPath = Project::GetAssetDirectory() / "AssetPack.hblap";
    }

    void RuntimeAssetManager::InitializeRT()
    {

    }

    void RuntimeAssetManager::CleanRT()
    {

    }

    bool RuntimeAssetManager::IsAssetValid(Handle<Asset> handle)
    {
        return handle.IsValid() && GetAssetMetadata(handle) != nullptr;
    }

    bool RuntimeAssetManager::IsAssetLoaded(Handle<Asset> handle)
    {
        if (!IsAssetValid(handle))
        {
            return false;
        }

        Asset* asset = GetAssetMetadata(handle);
        return asset->Loaded;
    }

    void RuntimeAssetManager::RegisterAssets()
    {
        // Load asset pack file.
        AssetPackSerializer serializer(&m_AssetPack);
        serializer.Deserialize(m_AssetPackPath);

        // Register all the assets from the asset pack.
        for (const auto& [assetUUID, assetInfo] : m_AssetPack.Assets)
        {
            AssetType assetType = (AssetType)assetInfo.Type;
            uint8_t builtInAssetType = assetInfo.BuiltInAssetType;

            switch (assetType)
            {
            case AssetType::Texture:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "texture-asset", .type = AssetType::Texture, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Shader:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "shader-asset", .type = AssetType::Shader, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Material:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "material-asset", .type = AssetType::Material, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Scene:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "scene-asset", .type = AssetType::Scene, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Mesh:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "mesh-asset", .type = AssetType::Mesh, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Prefab:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "prefab-asset", .type = AssetType::Prefab, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Script:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "script-asset", .type = AssetType::Script, .pin = assetInfo.Pinned, });
                break;
            case AssetType::Sound:
                CreateAsset(assetUUID, builtInAssetType, { .debugName = "sound-asset", .type = AssetType::Sound, .pin = assetInfo.Pinned, });
                break;
            case AssetType::None:
                HBL2_CORE_ERROR("Aborting asset creation, asset type is None.");
                break;
            }
        }
    }

    void RuntimeAssetManager::DeregisterAssets()
    {
        WaitForAsyncJobs();

        // Delete assets.
        for (const auto handle : m_RegisteredAssets)
        {
            DeleteAssetImmediate(handle);
        }

        // Clear asset handle caches.
        m_RegisteredAssets.clear();
        m_RegisteredAssetMap.clear();
        m_BuiltInAssets.clear();
        m_BuiltInShaderAssets.clear();
        m_BuiltInMeshAssets.clear();
        m_LitMaterialAsset = {};
        m_UnlitMaterialAsset = {};
    }

    Handle<Asset> RuntimeAssetManager::CreateAsset(UUID assetUUID, uint8_t builtInAssetType, const AssetDescriptor&& desc)
    {
        auto handle = GetHandleFromUUID(assetUUID);

        if (IsAssetValid(handle))
        {
            return handle;
        }

        handle = m_AssetPool.Insert(Asset(std::forward<const AssetDescriptor>(desc)));

        Asset* asset = GetAssetMetadata(handle);
        asset->UUID = assetUUID;

        m_RegisteredAssets.push_back(handle);
        m_RegisteredAssetMap[asset->UUID] = handle;

        // Cache the asset handle if its a built in asset.
        if (builtInAssetType != 0)
        {
            if (asset->Type == AssetType::Shader)
            {
                m_BuiltInAssets.push_back(handle);
                m_BuiltInShaderAssets[(BuiltInShader)builtInAssetType] = handle;
            }
            else if (asset->Type == AssetType::Mesh)
            {
                m_BuiltInAssets.push_back(handle);
                m_BuiltInMeshAssets[(BuiltInMesh)builtInAssetType] = handle;
            }
            else if (asset->Type == AssetType::Material)
            {
                m_BuiltInAssets.push_back(handle);

                BuiltInMaterial materialType = (BuiltInMaterial)builtInAssetType;
                if (materialType == BuiltInMaterial::LIT)
                {
                    m_LitMaterialAsset = handle;
                }
                else if (materialType == BuiltInMaterial::UNLIT)
                {
                    m_UnlitMaterialAsset = handle;
                }
            }
        }

        return handle;
    }

    uint32_t RuntimeAssetManager::LoadAsset(Handle<Asset> handle)
    {
        Asset* asset = GetAssetMetadata(handle);
        if (asset == nullptr)
        {
            return 0;
        }

        auto& assetInfo = m_AssetPack.Assets[asset->UUID];

        FileStreamReader stream(m_AssetPackPath);
        stream.SetStreamPosition(assetInfo.PackedOffset);

        switch (asset->Type)
        {
        case AssetType::Texture:
            asset->Indentifier = ImportTexture(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Shader:
            asset->Indentifier = ImportShader(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Material:
            asset->Indentifier = ImportMaterial(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Mesh:
            asset->Indentifier = ImportMesh(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Scene:
            asset->Indentifier = ImportScene(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Sound:
            asset->Indentifier = ImportSound(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Prefab:
            asset->Indentifier = ImportPrefab(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::Script:
            asset->Indentifier = ImportScript(asset, stream).Pack();
            asset->Loaded = (asset->Indentifier != 0);
            return asset->Indentifier;
        case AssetType::None:
            return 0;
        }

        return 0;
    }

    void RuntimeAssetManager::UnloadAsset(Handle<Asset> handle)
    {
        Asset* asset = GetAssetMetadata(handle);

        if (asset == nullptr)
        {
            return;
        }

        switch (asset->Type)
        {
        case AssetType::Texture:
            UnloadTexture(asset);
            break;
        case AssetType::Shader:
            UnloadShader(asset);
            break;
        case AssetType::Mesh:
            UnloadMesh(asset);
            break;
        case AssetType::Material:
            UnloadMaterial(asset);
            break;
        case AssetType::Scene:
            UnloadScene(asset);
            break;
        case AssetType::Sound:
            UnloadSound(asset);
            break;
        case AssetType::Prefab:
            UnloadPrefab(asset);
            break;
        case AssetType::Script:
            UnloadScript(asset);
            break;
        case AssetType::None:
            break;
        }
    }

    /// Import methods

    Handle<Texture> RuntimeAssetManager::ImportTexture(Asset* asset, FileStreamReader& stream)
    {
        int width, height;
        uint64_t format;
        Format textureFormat;

        stream.ReadRaw(width);
        stream.ReadRaw(height);
        stream.ReadRaw(format);

        textureFormat = (Format)format;

        ByteSpan textureData;
        stream.ReadBytes(textureData);

        // Create the texture.
        auto texture = ResourceManager::Instance->CreateTexture({
            .debugName = "runtime-texture",
            .dimensions = { width, height, 1 },
            .format = textureFormat,
            .internalFormat = textureFormat,
            .usage = { TextureUsage::SAMPLED, TextureUsage::COPY_DST },
            .aspect = TextureAspect::COLOR,
            .sampler = { .filter = TextureFilter::LINEAR },
            .initialData = textureData.data(),
        });

        return texture;
    }

    Handle<Shader> RuntimeAssetManager::ImportShader(Asset* asset, FileStreamReader& stream)
    {
        AssetPackFormat::Shader shaderAssetPackFormat;

        stream.ReadRaw<AssetPackFormat::Shader::FileHeader>(shaderAssetPackFormat.Header);
        bool validHeader = memcmp(shaderAssetPackFormat.Header.HEADER, "HBLSD", 5) == 0;
        HBL2_CORE_ASSERT(validHeader, "Invalid asset pack shader header, aborting shader asset load!");
        if (!validHeader)
        {
            return Handle<Shader>();
        }

        if (shaderAssetPackFormat.Header.Version != AssetPack::CurrentVersion)
        {
            HBL2_CORE_ERROR("AssetPack shader file format version {} is not compatible with current version {}", shaderAssetPackFormat.Header.Version, AssetPackFormat::Shader::CurrentVersion);
            return Handle<Shader>();
        }

        // Retrieve shader type.
        ShaderType shaderType = ShaderType::NONE;
        {
            uint32_t type = 0;
            stream.ReadRaw<uint32_t>(type);
            shaderType = (ShaderType)type;
        }

        // Retrieve shader variants.
        {
            uint32_t shaderVariantCount = 0;
            stream.ReadRaw<uint32_t>(shaderVariantCount);
            shaderAssetPackFormat.Data.ShaderVariants.resize(shaderVariantCount);
            stream.ReadSpan<ShaderDescriptor::RenderPipeline::PackedVariant>(shaderAssetPackFormat.Data.ShaderVariants, shaderVariantCount);
        }
        
        // Retrieve shader vertex buffer bindings.
        {
            uint32_t vertexBufferBindingSize = 0;
            stream.ReadRaw<uint32_t>(vertexBufferBindingSize);
            for (uint32_t i = 0; i < vertexBufferBindingSize; i++)
            {
                ShaderDescriptor::RenderPipeline::VertexBufferBinding vertexBufferBinding = {};

                stream.ReadRaw<uint32_t>(vertexBufferBinding.bufferBinding);
                stream.ReadRaw<uint32_t>(vertexBufferBinding.byteStride);
                uint32_t attributeSize = 0;
                stream.ReadRaw<uint32_t>(attributeSize);
                vertexBufferBinding.attributes.resize(attributeSize);
                stream.ReadSpan<ShaderDescriptor::RenderPipeline::VertexBufferBinding::Attribute>(vertexBufferBinding.attributes, attributeSize);

                shaderAssetPackFormat.Data.VertexBufferBindings.push_back(vertexBufferBinding);
            }
        }

        // Retrieve shader bind group layouts.
        StaticDArray<Handle<BindGroupLayout>, 4> bindGroupLayouts;
        {
            uint32_t bindGroupLayoutDescriptorSize = 0;
            stream.ReadRaw<uint32_t>(bindGroupLayoutDescriptorSize);
            shaderAssetPackFormat.Data.BindGroupLayoutDescriptors.resize(bindGroupLayoutDescriptorSize);
            for (uint32_t i = 0; i < bindGroupLayoutDescriptorSize; i++)
            {
                auto& textureBindings = shaderAssetPackFormat.Data.BindGroupLayoutDescriptors[i].textureBindings;

                uint32_t textureBindingCount = 0;
                stream.ReadRaw<uint32_t>(textureBindingCount);
                textureBindings.resize(textureBindingCount);
                stream.ReadSpan<AssetPackFormat::BindGroupLayoutDescriptor::TextureBinding>(textureBindings, textureBindingCount);

                auto& bufferBindings = shaderAssetPackFormat.Data.BindGroupLayoutDescriptors[i].bufferBindings;

                uint32_t bufferBindingCount = 0;
                stream.ReadRaw<uint32_t>(bufferBindingCount);
                bufferBindings.resize(bufferBindingCount);
                stream.ReadSpan<AssetPackFormat::BindGroupLayoutDescriptor::BufferBinding>(bufferBindings, bufferBindingCount);
            }

            for (auto& bindGroupLayoutDescriptor : shaderAssetPackFormat.Data.BindGroupLayoutDescriptors)
            {
                auto& textureBindings = bindGroupLayoutDescriptor.textureBindings;
                auto& bufferBindings = bindGroupLayoutDescriptor.bufferBindings;

                if (!textureBindings.empty() || !bufferBindings.empty())
                {
                    // Create the shader bind group layout resource.
                    Handle<BindGroupLayout> bindGroupLayout = ResourceManager::Instance->CreateBindGroupLayout({
                        .textureBindings = { (const BindGroupLayoutDescriptor::TextureBinding*)textureBindings.data(), textureBindings.size() },
                        .bufferBindings = { (const BindGroupLayoutDescriptor::BufferBinding*)bufferBindings.data(), bufferBindings.size() },
                    });

                    bindGroupLayouts.push_back(bindGroupLayout);
                }
                else
                {
                    bindGroupLayouts.push_back(Renderer::Instance->GetEmptyBindingsLayout());
                }
            }
        }

        // Retrieve shader bind group.
        Handle<BindGroup> shaderBindGroup;
        {
            // Deserialize shader bind group texture entries.
            auto& textureEntries = shaderAssetPackFormat.Data.ShaderBindGroupDescriptor.textures;

            uint32_t textureEntryCount = 0;
            stream.ReadRaw<uint32_t>(textureEntryCount);
            textureEntries.resize(textureEntryCount);
            stream.ReadSpan<AssetPackFormat::Shader::Metadata::BindGroupDescriptor::TextureEntry>(textureEntries, textureEntryCount);

            // Deserialize shader bind group buffer entries.
            auto& bufferEntries = shaderAssetPackFormat.Data.ShaderBindGroupDescriptor.buffers;

            uint32_t bufferEntryCount = 0;
            stream.ReadRaw<uint32_t>(bufferEntryCount);
            bufferEntries.resize(bufferEntryCount);
            for (uint32_t i = 0; i < bufferEntryCount; i++)
            {
                stream.ReadRaw<uint32_t>(bufferEntries[i].byteOffset);
                stream.ReadRaw<uint32_t>(bufferEntries[i].range);

                uint32_t bufferUsageFlags = 0;
                stream.ReadRaw<uint32_t>(bufferUsageFlags);
                bufferEntries[i].buffer.usage.SetRaw(bufferUsageFlags);

                uint32_t memoryUsage = 0;
                stream.ReadRaw<uint32_t>(memoryUsage);
                bufferEntries[i].buffer.memoryUsage = (MemoryUsage)memoryUsage;

                ByteSpan bufferBytes;
                stream.ReadBytes(bufferBytes);

                bufferEntries[i].buffer.initialData = bufferBytes.data();
                bufferEntries[i].buffer.byteSize = (uint32_t)bufferBytes.size();
            }

            // Populate actual texture entries that will be used to create the bind group.
            StaticDArray<BindGroupDescriptor::TextureEntry, 8> finalTextureEntries;
            for (auto& textureEntry : textureEntries)
            {
                finalTextureEntries.push_back({ AssetManager::Instance->GetAsset<Texture>(textureEntry.texture) });
            }

            // Populate actual buffer entries that will be used to create the bind group.
            StaticDArray<BindGroupDescriptor::BufferEntry, 8> finalBufferEntries;
            for (auto& bufferEntry : bufferEntries)
            {
                auto userBuffer = ResourceManager::Instance->CreateBuffer({
                    .debugName = "shader-uniform-buffer",
                    .usage = bufferEntry.buffer.usage,
                    .memoryUsage = bufferEntry.buffer.memoryUsage,
                    .byteSize = bufferEntry.buffer.byteSize,
                    .initialData = bufferEntry.buffer.initialData,
                });

                // TODO: Delete bufferEntry.buffer.initialData since it was allocated with malloc?

                finalBufferEntries.push_back({ .buffer = userBuffer });
            }

            // If there is only one texture and is not set, use the built in white texture.
            if (finalTextureEntries.size() == 1)
            {
                if (!finalTextureEntries[0].texture.IsValid())
                {
                    finalTextureEntries[0].texture = ResourceManager::Instance->WhiteTexture;
                }
            }

            if (!finalBufferEntries.empty() || !finalTextureEntries.empty())
            {
                // Create the shader bind group resource.
                shaderBindGroup = ResourceManager::Instance->CreateBindGroup({
                    .debugName = "shader-bind-group",
                    .layout = bindGroupLayouts[1],
                    .textures = finalTextureEntries,
                    .buffers = finalBufferEntries,
                });
            }
        }        

        // Retrieve shader specialization constants per variant.
        StaticDArray<Span<const ShaderConstant>, 16> specConstantsPerVariant;
        {
            uint32_t specializationConstantsPerVariantCount = 0;
            stream.ReadRaw<uint32_t>(specializationConstantsPerVariantCount);
            shaderAssetPackFormat.Data.SpecializationConstantsPerVariant.resize(specializationConstantsPerVariantCount);
            for (uint32_t i = 0; i < specializationConstantsPerVariantCount; i++)
            {
                auto& variantSpecializationConstants = shaderAssetPackFormat.Data.SpecializationConstantsPerVariant[i];

                uint32_t variantSpecializationConstantCount = 0;
                stream.ReadRaw<uint32_t>(variantSpecializationConstantCount);
                variantSpecializationConstants.resize(variantSpecializationConstantCount);
                stream.ReadSpan<ShaderConstant>(variantSpecializationConstants, variantSpecializationConstantCount);
            }

            for (const auto& constants : shaderAssetPackFormat.Data.SpecializationConstantsPerVariant)
            {
                specConstantsPerVariant.push_back(Span<const ShaderConstant>(constants.data(), constants.size()));
            }
        }       

        // Create shader resource appropriately.
        Handle<Shader> shader;
        if (shaderType != ShaderType::COMPUTE)
        {
            // Retrieve shader code.
            {
                stream.ReadBytes(shaderAssetPackFormat.Data.VertexShaderCode);
                stream.ReadBytes(shaderAssetPackFormat.Data.FragmentShaderCode);
            }

            Handle<RenderPass> shaderRenderPass;

            switch (shaderType)
            {
            case ShaderType::LIT:
            case ShaderType::UNLIT:
                shaderRenderPass = Renderer::Instance->GetRenderingRenderPass();
                break;
            case ShaderType::DEBUG_DRAW:
            case ShaderType::FULLSCREEN:
                shaderRenderPass = Renderer::Instance->GetFullscreenRenderPass();
                break;
            case ShaderType::DEPTH_ONLY:
                shaderRenderPass = Renderer::Instance->GetDepthOnlyRenderPass();
                break;
            }

            Span<const Handle<BindGroupLayout>> shaderBindGroups;

            if (shaderType != ShaderType::FULLSCREEN && shaderType != ShaderType::DEBUG_DRAW)
            {
                shaderBindGroups = {
                    bindGroupLayouts[0],	// Global bind group			(0)
                    bindGroupLayouts[1],	// Global user bind group		(1)
                    bindGroupLayouts[2],	// Material / user bind group	(2)
                    bindGroupLayouts[3],    // Draw bind group				(3)
                };
            }
            else
            {
                shaderBindGroups = {
                    bindGroupLayouts[0],
                };
            }
            
            auto& vertexShaderCode = shaderAssetPackFormat.Data.VertexShaderCode;
            auto& fragmentShaderCode = shaderAssetPackFormat.Data.FragmentShaderCode;

            shader = ResourceManager::Instance->CreateShader({
                .debugName = "runtime-shader",
                .VS { .code = { (uint8_t*)vertexShaderCode.data(), vertexShaderCode.size() }, .entryPoint = "mainVS" },
                .FS { .code = { (uint8_t*)fragmentShaderCode.data(), fragmentShaderCode.size() }, .entryPoint = "mainPS" },
                .bindGroups = shaderBindGroups,
                .renderPipeline {
                    .vertexBufferBindings = shaderAssetPackFormat.Data.VertexBufferBindings,
                    .variants = shaderAssetPackFormat.Data.ShaderVariants,
                    .specializationConstantsPerVariant = { specConstantsPerVariant.data(), specConstantsPerVariant.size() },
                },
                .renderPass = shaderRenderPass,
                .shaderBindGroup = shaderBindGroup,
            });
        }
        else
        {
            // Retrieve shader code.
            stream.ReadBytes(shaderAssetPackFormat.Data.ComputeShaderCode);
            stream.ReadRaw<glm::u16vec3>(shaderAssetPackFormat.Data.ThreadsPerThreadGroup);
            
            auto& computeShaderCode = shaderAssetPackFormat.Data.ComputeShaderCode;
            
            shader = ResourceManager::Instance->CreateShader({
                .debugName = "runtime-compute-shader",
                .type = ShaderKind::COMPUTE,
                .CS { .code = { (uint8_t*)computeShaderCode.data(), computeShaderCode.size() }, .entryPoint = "mainCS" },
                .bindGroups {
                    bindGroupLayouts[0],
                },
                .renderPipeline {
                    .variants = shaderAssetPackFormat.Data.ShaderVariants,
                },
                .threadsPerThreadGroup = shaderAssetPackFormat.Data.ThreadsPerThreadGroup,
            });
        }        

        return shader;
    }

    Handle<Material> RuntimeAssetManager::ImportMaterial(Asset* asset, FileStreamReader& stream)
    {
        AssetPackFormat::Material materialAssetPackFormat;

        stream.ReadRaw<AssetPackFormat::Material::FileHeader>(materialAssetPackFormat.Header);
        bool validHeader = memcmp(materialAssetPackFormat.Header.HEADER, "HBLMT", 5) == 0;
        HBL2_CORE_ASSERT(validHeader, "Invalid asset pack material header, aborting material asset load!");
        if (!validHeader)
        {
            return Handle<Material>();
        }

        if (materialAssetPackFormat.Header.Version != AssetPack::CurrentVersion)
        {
            HBL2_CORE_ERROR("AssetPack material file format version {} is not compatible with current version {}", materialAssetPackFormat.Header.Version, AssetPackFormat::Material::CurrentVersion);
            return Handle<Material>();
        }

        // Retrieve material type.
        uint32_t materialType = 0;
        {
            stream.ReadRaw<uint32_t>(materialType);
        }

        // Retrieve shader asset handle.
        Handle<Asset> shaderAssetHandle;
        {
            stream.ReadRaw<UUID>(materialAssetPackFormat.Data.ShaderUUID);
            shaderAssetHandle = AssetManager::Instance->GetHandleFromUUID(materialAssetPackFormat.Data.ShaderUUID);
            AssetManager::Instance->GetAsset<Shader>(materialAssetPackFormat.Data.ShaderUUID);
        }

        // Retrieve material variant hash.
        ShaderDescriptor::RenderPipeline::PackedVariant variantDesc;
        stream.ReadObject<ShaderDescriptor::RenderPipeline::PackedVariant>(variantDesc);

        // Retrieve material bind group.
        Handle<BindGroup> materialBindGroup;
        {
            // Deserialize material bind group layout.
            Handle<BindGroupLayout> bindGroupLayout;
            {
                auto& textureBindings = materialAssetPackFormat.Data.MaterialBindGroupDescriptor.layout.textureBindings;

                uint32_t textureBindingCount = 0;
                stream.ReadRaw<uint32_t>(textureBindingCount);
                textureBindings.resize(textureBindingCount);
                stream.ReadSpan<AssetPackFormat::BindGroupLayoutDescriptor::TextureBinding>(textureBindings, textureBindingCount);

                auto& bufferBindings = materialAssetPackFormat.Data.MaterialBindGroupDescriptor.layout.bufferBindings;

                uint32_t bufferBindingCount = 0;
                stream.ReadRaw<uint32_t>(bufferBindingCount);
                bufferBindings.resize(bufferBindingCount);
                stream.ReadSpan<AssetPackFormat::BindGroupLayoutDescriptor::BufferBinding>(bufferBindings, bufferBindingCount);

                // Create the material bind group layout resource.
                bindGroupLayout = ResourceManager::Instance->CreateBindGroupLayout({
                    .textureBindings = { (const BindGroupLayoutDescriptor::TextureBinding*)textureBindings.data(), textureBindings.size() },
                    .bufferBindings = { (const BindGroupLayoutDescriptor::BufferBinding*)bufferBindings.data(), bufferBindings.size() },
                });
            }

            // Deserialize material bind group texture entries.
            auto& textureEntries = materialAssetPackFormat.Data.MaterialBindGroupDescriptor.textures;

            uint32_t textureEntryCount = 0;
            stream.ReadRaw<uint32_t>(textureEntryCount);
            textureEntries.resize(textureEntryCount);
            stream.ReadSpan<AssetPackFormat::Material::Metadata::BindGroupDescriptor::TextureEntry>(textureEntries, textureEntryCount);

            // Deserialize material bind group buffer entries.
            auto& bufferEntries = materialAssetPackFormat.Data.MaterialBindGroupDescriptor.buffers;

            uint32_t bufferEntryCount = 0;
            stream.ReadRaw<uint32_t>(bufferEntryCount);
            bufferEntries.resize(bufferEntryCount);
            for (uint32_t i = 0; i < bufferEntryCount; i++)
            {
                stream.ReadRaw<uint32_t>(bufferEntries[i].byteOffset);
                stream.ReadRaw<uint32_t>(bufferEntries[i].range);

                uint32_t bufferUsageFlags = 0;
                stream.ReadRaw<uint32_t>(bufferUsageFlags);
                bufferEntries[i].buffer.usage.SetRaw(bufferUsageFlags);

                uint32_t memoryUsage = 0;
                stream.ReadRaw<uint32_t>(memoryUsage);
                bufferEntries[i].buffer.memoryUsage = (MemoryUsage)memoryUsage;

                ByteSpan bufferBytes;
                stream.ReadBytes(bufferBytes);

                bufferEntries[i].buffer.initialData = bufferBytes.data();
                bufferEntries[i].buffer.byteSize = bufferBytes.size();
            }

            // Populate actual texture entries that will be used to create the bind group.
            StaticDArray<BindGroupDescriptor::TextureEntry, 8> finalTextureEntries;
            for (auto& textureEntry : textureEntries)
            {
                finalTextureEntries.push_back({ AssetManager::Instance->GetAsset<Texture>(textureEntry.texture) });
            }

            // Populate actual buffer entries that will be used to create the bind group.
            StaticDArray<BindGroupDescriptor::BufferEntry, 8> finalBufferEntries;
            for (auto& bufferEntry : bufferEntries)
            {
                auto userBuffer = ResourceManager::Instance->CreateBuffer({
                    .debugName = "shader-uniform-buffer",
                    .usage = bufferEntry.buffer.usage,
                    .memoryUsage = bufferEntry.buffer.memoryUsage,
                    .byteSize = bufferEntry.buffer.byteSize,
                    .initialData = bufferEntry.buffer.initialData,
                });
                
                // TODO: Delete bufferEntry.buffer.initialData since it was allocated with malloc?

                finalBufferEntries.push_back({ .buffer = userBuffer });
            }

            // If there is only one texture and is not set, use the built in white texture.
            if (finalTextureEntries.size() == 1)
            {
                if (!finalTextureEntries[0].texture.IsValid())
                {
                    finalTextureEntries[0].texture = ResourceManager::Instance->WhiteTexture;
                }
            }

            // Create the material bind group resource.
            materialBindGroup = ResourceManager::Instance->CreateBindGroup({
                .debugName = "material-bind-group",
                .layout = bindGroupLayout,
                .textures = finalTextureEntries,
                .buffers = finalBufferEntries,
            });
        }

        uint32_t dynamicUniformBufferRange = (materialType == 0 ? sizeof(PerDrawDataSprite) : sizeof(PerDrawData));

        auto drawBindings = ResourceManager::Instance->CreateBindGroup({
            .debugName = "bind-group",
            .layout = Renderer::Instance->GetDynamicBindingsLayout(),
            .buffers = { { .buffer = Renderer::Instance->TempUniformRingBuffer->GetBuffer(), .range = dynamicUniformBufferRange }, }
        });

        // Create material resource.
        auto material = ResourceManager::Instance->CreateMaterial({
            .debugName = "runtime-material",
            .shaderAsset = shaderAssetHandle,
            .drawBindGroup = drawBindings,
            .materialBindGroup = materialBindGroup,
        });

        Material* mat = ResourceManager::Instance->GetMaterial(material);
        mat->VariantHash = variantDesc;

        return material;
    }

    Handle<Mesh> RuntimeAssetManager::ImportMesh(Asset* asset, FileStreamReader& stream)
    {
        AssetPackFormat::Mesh meshAssetPackFormat;

        stream.ReadRaw<AssetPackFormat::Mesh::FileHeader>(meshAssetPackFormat.Header);
        bool validHeader = memcmp(meshAssetPackFormat.Header.HEADER, "HBLMS", 5) == 0;
        HBL2_CORE_ASSERT(validHeader, "Invalid asset pack mesh header, aborting mesh asset load!");
        if (!validHeader)
        {
            return Handle<Mesh>();
        }

        if (meshAssetPackFormat.Header.Version != AssetPack::CurrentVersion)
        {
            HBL2_CORE_ERROR("AssetPack mesh file format version {} is not compatible with current version {}", meshAssetPackFormat.Header.Version, AssetPackFormat::Mesh::CurrentVersion);
            return Handle<Mesh>();
        }

        ScratchArena scratch(*JobSystem::Get().GetWorkerArena());

        // Retrieve mesh flags.
        {
            uint32_t meshFlags;
            stream.ReadRaw<uint32_t>(meshFlags);
            meshAssetPackFormat.Data.Flags.SetRaw(meshFlags);
        }

        // Retrieve mesh descriptor.
        {
            uint32_t meshDescriptorCount;
            stream.ReadRaw<uint32_t>(meshDescriptorCount);
            meshAssetPackFormat.Data.MeshDescriptors = FixedArray<AssetPackFormat::Mesh::Metadata::MeshDescriptor>(scratch.GetArena(), meshDescriptorCount);
            meshAssetPackFormat.Data.MeshDescriptors.resize(meshDescriptorCount);
            stream.ReadSpan<AssetPackFormat::Mesh::Metadata::MeshDescriptor>({ meshAssetPackFormat.Data.MeshDescriptors.data(), meshAssetPackFormat.Data.MeshDescriptors.size() }, meshDescriptorCount);

            if (meshAssetPackFormat.Data.Flags.IsSet(AssetPackFormat::Mesh::MeshFlags::IsSkinned))
            {
                // Retrieve skeleton descriptor.
                uint32_t skeletonParentCount;
                stream.ReadRaw<uint32_t>(skeletonParentCount);
                meshAssetPackFormat.Data.Skeleton.parents.resize(skeletonParentCount);
                stream.ReadSpan<int16_t>(meshAssetPackFormat.Data.Skeleton.parents, skeletonParentCount);

                uint32_t skeletonInverseBindCount;
                stream.ReadRaw<uint32_t>(skeletonInverseBindCount);
                meshAssetPackFormat.Data.Skeleton.inverseBind.resize(skeletonInverseBindCount);
                stream.ReadSpan<glm::mat4>(meshAssetPackFormat.Data.Skeleton.inverseBind, skeletonInverseBindCount);

                uint32_t skeletonBindPoseCount;
                stream.ReadRaw<uint32_t>(skeletonBindPoseCount);
                meshAssetPackFormat.Data.Skeleton.bindPose.resize(skeletonBindPoseCount);
                stream.ReadSpan<JointTransform>(meshAssetPackFormat.Data.Skeleton.bindPose, skeletonBindPoseCount);

                stream.ReadRaw<glm::mat4>(meshAssetPackFormat.Data.Skeleton.rootTransform);

                // Retrieve animation clip descriptors.
                uint32_t animationDescCount;
                stream.ReadRaw<uint32_t>(animationDescCount);
                meshAssetPackFormat.Data.AnimationClipDescriptors = FixedArray<AnimationClipDescriptor>(scratch.GetArena(), animationDescCount);
                meshAssetPackFormat.Data.AnimationClipDescriptors.resize(animationDescCount);
                stream.ReadSpan<AnimationClipDescriptor>({ meshAssetPackFormat.Data.AnimationClipDescriptors.data(), meshAssetPackFormat.Data.AnimationClipDescriptors.size() }, animationDescCount);
            }
        }

        // Assemble actual mesh descriptor elements from deserialized data.
        std::vector<MeshPartDescriptor> meshDescriptors(meshAssetPackFormat.Data.MeshDescriptors.size());

        for (uint32_t i = 0; i < meshAssetPackFormat.Data.MeshDescriptors.size(); i++)
        {
            auto& meshPart = meshAssetPackFormat.Data.MeshDescriptors[i];

            meshDescriptors[i].indexBuffer = ResourceManager::Instance->CreateBuffer(std::move(meshPart.indexBuffer));
            meshDescriptors[i].vertexBuffers.push_back(ResourceManager::Instance->CreateBuffer(std::move(meshPart.vertexBuffer)));

            if (meshAssetPackFormat.Data.Flags.IsSet(AssetPackFormat::Mesh::MeshFlags::IsSkinned))
            {
                meshDescriptors[i].skinBuffer = ResourceManager::Instance->CreateBuffer(std::move(meshPart.skinBuffer));
            }

            meshDescriptors[i].importedLocalTransform = meshPart.importedLocalTransform;

            meshDescriptors[i].subMeshes.resize(meshPart.subMeshes.size());

            for (uint32_t j = 0; j < meshPart.subMeshes.size(); j++)
            {
                auto& subMesh = meshPart.subMeshes[j];

                meshDescriptors[i].subMeshes[j].indexOffset = subMesh.indexOffset;
                meshDescriptors[i].subMeshes[j].indexCount = subMesh.indexCount;
                meshDescriptors[i].subMeshes[j].vertexOffset = subMesh.vertexOffset;
                meshDescriptors[i].subMeshes[j].vertexCount = subMesh.vertexCount;
                meshDescriptors[i].subMeshes[j].minVertex = subMesh.minVertex;
                meshDescriptors[i].subMeshes[j].maxVertex = subMesh.maxVertex;
            }
        }

        Handle<Skeleton> skeleton = ResourceManager::Instance->CreateSkeleton(std::move(meshAssetPackFormat.Data.Skeleton));

        std::vector<Handle<AnimationClip>> animationClips(meshAssetPackFormat.Data.AnimationClipDescriptors.size());

        for (uint32_t i = 0; i < meshAssetPackFormat.Data.AnimationClipDescriptors.size(); i++)
        {
            meshAssetPackFormat.Data.AnimationClipDescriptors[i].skeleton = skeleton;
            animationClips[i] = ResourceManager::Instance->CreateAnimationClip(std::move(meshAssetPackFormat.Data.AnimationClipDescriptors[i]));
        }

        // Create mesh resource.
        auto mesh = ResourceManager::Instance->CreateMesh({
            .debugName = "runtime-mesh",
            .meshes = std::move(meshDescriptors),
            .skeleton = skeleton,
            .animationClips = std::move(animationClips),
        });

        return mesh;
    }

    Handle<Scene> RuntimeAssetManager::ImportScene(Asset* asset, FileStreamReader& stream)
    {
        AssetPackFormat::Scene sceneAssetPackFormat;

        stream.ReadRaw<AssetPackFormat::Scene::FileHeader>(sceneAssetPackFormat.Header);
        bool validHeader = memcmp(sceneAssetPackFormat.Header.HEADER, "HBLSC", 5) == 0;
        HBL2_CORE_ASSERT(validHeader, "Invalid asset pack scene header, aborting scene asset load!");
        if (!validHeader)
        {
            return Handle<Scene>();
        }

        if (sceneAssetPackFormat.Header.Version != AssetPack::CurrentVersion)
        {
            HBL2_CORE_ERROR("AssetPack scene file format version {} is not compatible with current version {}", sceneAssetPackFormat.Header.Version, AssetPackFormat::Scene::CurrentVersion);
            return Handle<Scene>();
        }

        // Retrieve scene descriptor.
        stream.ReadObject<SceneDescriptor>(sceneAssetPackFormat.Data.Descriptor);

        // Create scene resource.
        auto sceneHandle = ResourceManager::Instance->CreateScene(std::move(sceneAssetPackFormat.Data.Descriptor));

        // Retrieve scene object.
        Scene* scene = ResourceManager::Instance->GetScene(sceneHandle);

        if (scene == nullptr)
        {
            HBL2_CORE_ERROR("Scene asset \"{0}\" is invalid, aborting scene load.", asset->FilePath.filename().stem().string());
            return Handle<Scene>();
        }

        // Register built-in systems.
        scene->RegisterSystem<HierachySystem>();
        scene->RegisterSystem<CameraSystem>();
        scene->RegisterSystem<AnimationSystem>();
        scene->RegisterSystem<TerrainSystem>();
        scene->RegisterSystem<SoundSystem>(SystemType::Runtime);
        scene->RegisterSystem<Physics2dSystem>(SystemType::Runtime);
        scene->RegisterSystem<Physics3dSystem>(SystemType::Runtime);
        scene->RegisterSystem<AnimationCurveSystem>();
        scene->RegisterSystem<SkeletonPoseSystem>();
        scene->RegisterSystem<RenderingSystem>();

        RuntimeSceneSerializer serializer(scene);
        serializer.Deserialize(stream);

        return sceneHandle;
    }

    Handle<Prefab> RuntimeAssetManager::ImportPrefab(Asset* asset, FileStreamReader& stream)
    {
        AssetPackFormat::Prefab prefabAssetPackFormat;

        stream.ReadRaw<AssetPackFormat::Prefab::FileHeader>(prefabAssetPackFormat.Header);
        bool validHeader = memcmp(prefabAssetPackFormat.Header.HEADER, "HBLPF", 5) == 0;
        HBL2_CORE_ASSERT(validHeader, "Invalid asset pack prefab header, aborting prefab asset load!");
        if (!validHeader)
        {
            return Handle<Prefab>();
        }

        if (prefabAssetPackFormat.Header.Version != AssetPack::CurrentVersion)
        {
            HBL2_CORE_ERROR("AssetPack prefab file format version {} is not compatible with current version {}", prefabAssetPackFormat.Header.Version, AssetPackFormat::Prefab::CurrentVersion);
            return Handle<Prefab>();
        }

        // Retrieve prefab descriptor.
        stream.ReadObject<PrefabDescriptor>(prefabAssetPackFormat.Data.Descriptor);

        // Create prefab resource.
        auto prefabHandle = ResourceManager::Instance->CreatePrefab(std::move(prefabAssetPackFormat.Data.Descriptor));

        // Retrieve prefab object.
        Prefab* prefab = ResourceManager::Instance->GetPrefab(prefabHandle);

        if (prefab == nullptr)
        {
            HBL2_CORE_ERROR("Prefab asset \"{0}\" is invalid, aborting prefab load.", asset->FilePath.filename().stem().string());
            return Handle<Prefab>();
        }

        // Deserialize the source prefab into the prefabs' sub-scene.
        RuntimePrefabSerializer serializer(prefab);
        serializer.Deserialize(stream);

        return prefabHandle;
    }

    Handle<Sound> RuntimeAssetManager::ImportSound(Asset* asset, FileStreamReader& stream)
    {
        return Handle<Sound>();
    }

    Handle<Script> RuntimeAssetManager::ImportScript(Asset* asset, FileStreamReader& stream)
    {
        return Handle<Script>();
    }

    /// Unload methods

    void RuntimeAssetManager::UnloadTexture(Asset* asset)
    {
        Handle<Texture> textureAssetHandle = Handle<Texture>::UnPack(asset->Indentifier);

        if (!textureAssetHandle.IsValid())
        {
            HBL2_CORE_WARN("Asset \"{0}\" has an invalid handle, skipping unload operation.", asset->DebugName);
            return;
        }

        if (!asset->Loaded)
        {
            HBL2_CORE_WARN("Asset \"{0}\" is already unloaded, skipping unload operation.", asset->DebugName);
            return;
        }

        ResourceManager::Instance->DeleteTexture(textureAssetHandle);

        asset->Loaded = false;
        asset->Indentifier = 0;
    }

    void RuntimeAssetManager::UnloadShader(Asset * asset)
    {
        Handle<Shader> shaderAssetHandle = Handle<Shader>::UnPack(asset->Indentifier);

        if (!shaderAssetHandle.IsValid())
        {
            HBL2_CORE_WARN("Asset \"{0}\" has an invalid handle, skipping unload operation.", asset->DebugName);
            return;
        }

        if (!asset->Loaded)
        {
            HBL2_CORE_WARN("Asset \"{0}\" is already unloaded, skipping unload operation.", asset->DebugName);
            return;
        }

        ResourceManager::Instance->DeleteShader(shaderAssetHandle);

        asset->Loaded = false;
        asset->Indentifier = 0;
    }

    void RuntimeAssetManager::UnloadMesh(Asset * asset)
    {
        Handle<Mesh> meshAssetHandle = Handle<Mesh>::UnPack(asset->Indentifier);

        if (!meshAssetHandle.IsValid())
        {
            HBL2_CORE_WARN("Asset \"{0}\" has an invalid handle, skipping unload operation.", asset->DebugName);
            return;
        }

        if (!asset->Loaded)
        {
            HBL2_CORE_WARN("Asset \"{0}\" is already unloaded, skipping unload operation.", asset->DebugName);
            return;
        }

        Mesh* mesh = ResourceManager::Instance->GetMesh(meshAssetHandle);

        if (mesh != nullptr)
        {
            for (auto& meshPart : mesh->Meshes)
            {
                ResourceManager::Instance->DeleteBuffer(meshPart.IndexBuffer);

                for (const auto vertexBuffer : meshPart.VertexBuffers)
                {
                    ResourceManager::Instance->DeleteBuffer(vertexBuffer);
                }
            }
        }

        ResourceManager::Instance->DeleteMesh(meshAssetHandle);

        asset->Loaded = false;
        asset->Indentifier = 0;
    }

    void RuntimeAssetManager::UnloadMaterial(Asset * asset)
    {
        Handle<Material> materialAssetHandle = Handle<Material>::UnPack(asset->Indentifier);

        if (!materialAssetHandle.IsValid())
        {
            HBL2_CORE_WARN("Asset \"{0}\" has an invalid handle, skipping unload operation.", asset->DebugName);
            return;
        }

        if (!asset->Loaded)
        {
            HBL2_CORE_WARN("Asset \"{0}\" is already unloaded, skipping unload operation.", asset->DebugName);
            return;
        }

        ResourceManager::Instance->DeleteMaterial(materialAssetHandle);

        asset->Loaded = false;
        asset->Indentifier = 0;
    }

    void RuntimeAssetManager::UnloadScene(Asset * asset)
    {
        Handle<Scene> sceneHandle = Handle<Scene>::UnPack(asset->Indentifier);

        if (!sceneHandle.IsValid())
        {
            HBL2_CORE_WARN("Asset \"{0}\" has an invalid resource handle, skipping unload operation.", asset->DebugName);
            return;
        }

        if (!asset->Loaded)
        {
            HBL2_CORE_WARN("Asset \"{0}\" is already unloaded, skipping unload operation.", asset->DebugName);
            return;
        }

        // Retrieve scene.
        Scene* currentScene = ResourceManager::Instance->GetScene(sceneHandle);

        // Clear entire scene.
        if (currentScene != nullptr)
        {
            currentScene->Clear();
        }

        // Delete from pool.
        ResourceManager::Instance->DeleteScene(sceneHandle);

        asset->Loaded = false;
        asset->Indentifier = 0;
    }

    void RuntimeAssetManager::UnloadSound(Asset * asset)
    {

    }

    void RuntimeAssetManager::UnloadPrefab(Asset * asset)
    {

    }

    void RuntimeAssetManager::UnloadScript(Asset* asset)
    {

    }
}
