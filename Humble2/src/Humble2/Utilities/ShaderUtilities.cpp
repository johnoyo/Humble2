#include "ShaderUtilities.h"

#include "SlangReflection.h"
#include "YamlUtilities.h"
#include "Asset/EditorAssetManager.h"
#include "Collections/StaticDArray.h"

#include "Project/Project.h"

#include <slang-com-ptr.h>
#include <slang.h>

namespace HBL2
{
    ShaderUtilities* ShaderUtilities::s_Instance = nullptr;

    static Slang::ComPtr<slang::IGlobalSession>* g_SLangGlobalSessions;

    ShaderUtilities& ShaderUtilities::Get()
    {
        HBL2_CORE_ASSERT(s_Instance != nullptr, "ShaderUtilities::s_Instance is null! Call ShaderUtilities::Initialize before use.");
        return *s_Instance;
    }

    void ShaderUtilities::Initialize()
    {
        HBL2_CORE_ASSERT(s_Instance == nullptr, "ShaderUtilities::s_Instance is not null! ShaderUtilities::Initialize has been called twice.");
        s_Instance = new ShaderUtilities;
    }

    void ShaderUtilities::Shutdown()
    {
        HBL2_CORE_ASSERT(s_Instance != nullptr, "ShaderUtilities::s_Instance is null!");

        delete s_Instance;
        s_Instance = nullptr;
    }

    ShaderUtilities::ShaderUtilities()
    {
        m_Reservation = Allocator::Arena.Reserve("ShaderUtilitiesPool", 16_MB);
        m_Arena.Initialize(&Allocator::Arena, 16_MB, m_Reservation);

        uint32_t globalSessionNum = std::thread::hardware_concurrency();

        g_SLangGlobalSessions = (Slang::ComPtr<slang::IGlobalSession>*)m_Arena.Alloc(globalSessionNum * sizeof(Slang::ComPtr<slang::IGlobalSession>), alignof(Slang::ComPtr<slang::IGlobalSession>));
        g_SLangGlobalSessions = m_Arena.ConstructArray<Slang::ComPtr<slang::IGlobalSession>>(g_SLangGlobalSessions, globalSessionNum);

        {
            HBL2_PROFILE("SLang Global Sessions Creation");

            // https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/08-compiling.html#creating-a-global-session

            JobContext ctx;
            JobSystem::Get().Dispatch(ctx, globalSessionNum, 1, [](JobDispatchArgs args)
            {
                slang::createGlobalSession(g_SLangGlobalSessions[args.jobIndex].writeRef());
            });
            JobSystem::Get().Wait(ctx);
        }
    }    

    std::string ShaderUtilities::ReadFile(const std::string& filepath)
    {
        const auto& shaderFilePath = std::filesystem::path(filepath);
        const auto& workingDir = Project::GetProjectDirectory().parent_path();
        auto shaderPath = std::filesystem::exists(shaderFilePath) ? shaderFilePath : workingDir / shaderFilePath;
        
        if (!std::filesystem::exists(shaderPath))
        {
            shaderPath = Project::GetAssetFileSystemPath(shaderFilePath);
        }
        
        std::string result;
        std::ifstream in(shaderPath, std::ios::in | std::ios::binary);

        if (in)
        {
            in.seekg(0, std::ios::end);
            size_t size = in.tellg();
            if (size != -1)
            {
                result.resize(size);
                in.seekg(0, std::ios::beg);
                in.read(&result[0], size);
            }
            else
            {
                HBL2_CORE_ERROR("Could not read from file '{0}'", filepath);
            }
        }
        else
        {
            HBL2_CORE_ERROR("Could not open file '{0}'", filepath);
        }

        return result;
    }

    CompilationResultData ShaderUtilities::Compile(const std::string& shaderFilePath, ShaderReflectionData* outReflectionData, bool attachLightingModules, bool forceRecompile)
    {
        HBL2_FUNC_PROFILE();

        // https://docs.shader-slang.org/en/stable/coming-from-glsl.html

        GraphicsAPI target = Renderer::Instance->GetAPI();
        RendererType rendererType = Renderer::Instance->GetRendererType();

        CreateCacheDirectoryIfNeeded(target, rendererType);

        const char* lightingProvider;

        switch (rendererType)
        {
        case RendererType::FORWARD:
            lightingProvider = "lighting_forward";
            break;
        case RendererType::FORWARD_PLUS:
            lightingProvider = "lighting_forward_plus";
            break;
        case RendererType::CUSTOM:
            lightingProvider = "lighting_custom";
            break;
        }

        const auto& shaderFilePathAsPath = std::filesystem::path(shaderFilePath);
        const auto& workingDir = Project::GetProjectDirectory().parent_path();
        auto shaderPath = std::filesystem::exists(shaderFilePathAsPath) ? shaderFilePathAsPath : workingDir / shaderFilePath;
        
        if (!std::filesystem::exists(shaderPath))
        {
            shaderPath = Project::GetAssetFileSystemPath(shaderFilePath);
        }

        const std::string modulesDir = (workingDir / "assets" / "shaders").string();
        const char* searchPaths[] = { modulesDir.c_str() };
        
        const auto& cacheDirectory = GetCacheDirectory(target, rendererType);

        uint32_t workerIndex = JobSystem::Get().GetWorkerIndex();

        // Target description.
        slang::TargetDesc targetDesc = {};

        switch (target)
        {
        case GraphicsAPI::VULKAN:
            // https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/a2-01-spirv-target-specific.html
            targetDesc.format = SLANG_SPIRV;
            targetDesc.flags = SLANG_TARGET_FLAG_GENERATE_SPIRV_DIRECTLY;
            targetDesc.profile = g_SLangGlobalSessions[workerIndex]->findProfile("spirv_1_3");
            break;
        case GraphicsAPI::METAL:
            targetDesc.format = SLANG_METAL_LIB;
            targetDesc.profile = g_SLangGlobalSessions[workerIndex]->findProfile("metal_3_2");
            break;
        default:
            HBL2_CORE_FATAL("Unsupported graphics backend!");
            exit(-1);
        }

        // Session description.
        slang::SessionDesc sessionDesc = {};
        sessionDesc.searchPaths = searchPaths;
        sessionDesc.searchPathCount = 1;
        sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;

        // https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/08-compiling.html

        std::array<slang::CompilerOptionEntry, 4> options;
        
        switch (target)
        {
        case GraphicsAPI::VULKAN:
            {
                options[0] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::EmitSpirvDirectly,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 },
                };
                options[1] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::VulkanUseEntryPointName,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 },
                };
                options[2] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::MatrixLayoutColumn,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 }
                };
                options[3] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::Optimization,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = SlangOptimizationLevel::SLANG_OPTIMIZATION_LEVEL_DEFAULT }
                };
                
                sessionDesc.compilerOptionEntries = options.data();
                sessionDesc.compilerOptionEntryCount = 4;
                
                break;
            }
        case GraphicsAPI::METAL:
            {
                options[0] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::MatrixLayoutColumn,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 }
                };
                options[1] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::Optimization,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = SlangOptimizationLevel::SLANG_OPTIMIZATION_LEVEL_DEFAULT }
                };
                
                sessionDesc.compilerOptionEntries = options.data();
                sessionDesc.compilerOptionEntryCount = 2;
                
                break;
            }
        default:
            HBL2_CORE_FATAL("Unsupported graphics backend!");
            exit(-1);
        }

        sessionDesc.targets = &targetDesc;
        sessionDesc.targetCount = 1;

        Slang::ComPtr<slang::ISession> session;
        if (SLANG_FAILED(g_SLangGlobalSessions[workerIndex]->createSession(sessionDesc, session.writeRef())))
        {
            HBL2_CORE_ERROR("Slang: Failed to create session");
            return {};
        }

        // Module.
        const std::string& shaderSource = ReadFile(shaderPath.string());

        Slang::ComPtr<slang::IBlob> diagnostics;
        Slang::ComPtr<slang::IModule> slangModule;
        slangModule = session->loadModuleFromSourceString(shaderPath.filename().stem().string().c_str(), shaderPath.string().c_str(), shaderSource.c_str(), diagnostics.writeRef());

        if (diagnostics)
        {
            HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics->getBufferPointer());
            diagnostics = nullptr;
        }

        if (!slangModule)
        {
            HBL2_CORE_ERROR("Slang: Failed to load shader module");
            return {};
        }

        // Load common module.
        Slang::ComPtr<slang::IModule> commonModule;
        Slang::ComPtr<slang::IBlob> diagnostics0;
        commonModule = session->loadModule("common", diagnostics0.writeRef());

        if (diagnostics0)
        {
            HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics0->getBufferPointer());
            diagnostics0 = nullptr;
        }

        if (!commonModule)
        {
            HBL2_CORE_ERROR("Slang: Failed to load shader module");
            return {};
        }

        // Load common lighting module if needed.
        Slang::ComPtr<slang::IModule> lightingCommonModule;
        if (attachLightingModules)
        {
            Slang::ComPtr<slang::IBlob> diagnostics1;
            lightingCommonModule = session->loadModule("lighting_common", diagnostics1.writeRef());

            if (diagnostics1)
            {
                HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics1->getBufferPointer());
                diagnostics1 = nullptr;
            }

            if (!lightingCommonModule)
            {
                HBL2_CORE_ERROR("Slang: Failed to load shader module");
                return {};
            }
        }

        // Load lighting provider module if needed.
        Slang::ComPtr<slang::IModule> lightingProviderModule;
        if (attachLightingModules)
        {
            Slang::ComPtr<slang::IBlob> diagnostics2;
            lightingProviderModule = session->loadModule(lightingProvider, diagnostics2.writeRef());

            if (diagnostics2)
            {
                HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics2->getBufferPointer());
                diagnostics2 = nullptr;
            }

            if (!lightingProviderModule)
            {
                HBL2_CORE_ERROR("Slang: Failed to load shader module");
                return {};
            }
        }

        // Entry points.
        SlangInt32 entryPointCount = slangModule->getDefinedEntryPointCount();
        if (entryPointCount == 0)
        {
            HBL2_CORE_ERROR("Slang: No entry points found in shader source");
            return {};
        }

        StaticDArray<Slang::ComPtr<slang::IEntryPoint>, 6> entryPoints;
        for (SlangInt32 i = 0; i < entryPointCount; ++i)
        {
            Slang::ComPtr<slang::IEntryPoint> ep;
            slangModule->getDefinedEntryPoint(i, ep.writeRef());
            entryPoints.push_back(std::move(ep));
        }

        // Composite + link.
        StaticDArray<slang::IComponentType*, 8> components;
        components.push_back(slangModule);

        components.push_back(commonModule);

        if (attachLightingModules)
        {
            components.push_back(lightingCommonModule);
            components.push_back(lightingProviderModule);
        }

        for (auto& ep : entryPoints)
        {
            components.push_back(ep.get());
        }

        Slang::ComPtr<slang::IComponentType> linkedProgram;
        if (SLANG_FAILED(session->createCompositeComponentType(components.data(), (SlangInt)components.size(), linkedProgram.writeRef(), diagnostics.writeRef())))
        {
            if (diagnostics)
            {
                HBL2_CORE_ERROR("Slang link error: {}", (const char*)diagnostics->getBufferPointer());
            }

            HBL2_CORE_ERROR("Slang: Failed to link shader program");
            return {};
        }

        // Compile one binary per entry point, each in its own buffer.
        CompilationResultData compilationResultData;

        for (SlangInt i = 0; i < (SlangInt)entryPoints.size(); ++i)
        {
            const char* shaderStageName = nullptr;
            const char* shaderStageExt = nullptr;
            
            switch (target)
            {
            case GraphicsAPI::VULKAN:
                shaderStageExt = ".spv";
                break;
            case GraphicsAPI::METAL:
                shaderStageExt = ".metallib";
                break;
            default:
                HBL2_CORE_FATAL("Unsupported graphics backend!");
                exit(-1);
            }

            if (IsVertexStage(i, entryPointCount))
            {
                shaderStageName = "vert";
            }
            else if (IsFragmentStage(i, entryPointCount))
            {
                shaderStageName = "frag";
            }
            else if (IsComputeStage(i, entryPointCount))
            {
                shaderStageName = "comp";
            }

            if (shaderStageName == nullptr)
            {
                HBL2_CORE_WARN("Slang: Unknown entry point name");
                continue;
            }

            Arena* workerArena = JobSystem::Get().GetWorkerArena();

            // Cache path per entry point.
            const auto& cachedPath = cacheDirectory / (shaderPath.filename().string() + ".cached." + shaderStageName + shaderStageExt);

            // Cache hit for this entry point.
            if (!forceRecompile)
            {
                std::ifstream in(cachedPath, std::ios::in | std::ios::binary);
                if (in.is_open())
                {
                    in.seekg(0, std::ios::end);
                    size_t size = (size_t)in.tellg();
                    in.seekg(0, std::ios::beg);

                    CompilationResultData::ShaderCode* shaderCode = nullptr;

                    if (IsVertexStage(i, entryPointCount))
                    {
                        compilationResultData.vertexShaderCode.ptr = (uint8_t*)workerArena->Alloc(size, alignof(uint8_t));
                        compilationResultData.vertexShaderCode.size = size;
                        shaderCode = &compilationResultData.vertexShaderCode;
                    }
                    else if (IsFragmentStage(i, entryPointCount))
                    {
                        compilationResultData.fragmentShaderCode.ptr = (uint8_t*)workerArena->Alloc(size, alignof(uint8_t));
                        compilationResultData.fragmentShaderCode.size = size;
                        shaderCode = &compilationResultData.fragmentShaderCode;
                    }
                    else if (IsComputeStage(i, entryPointCount))
                    {
                        compilationResultData.computeShaderCode.ptr = (uint8_t*)workerArena->Alloc(size, alignof(uint8_t));
                        compilationResultData.computeShaderCode.size = size;
                        shaderCode = &compilationResultData.computeShaderCode;
                    }

                    in.read(reinterpret_cast<char*>(shaderCode->ptr), size);
                    continue;
                }
            }

            // Compile.
            Slang::ComPtr<slang::IBlob> code;
            diagnostics = nullptr;

            if (SLANG_FAILED(linkedProgram->getEntryPointCode(i, 0, code.writeRef(), diagnostics.writeRef())))
            {
                if (diagnostics)
                {
                    HBL2_CORE_ERROR("Slang compile error: {}", (const char*)diagnostics->getBufferPointer());
                }

                HBL2_CORE_ERROR("Slang: Failed to get code for entry point {}", i);

                return {};
            }

            if (diagnostics)
            {
                HBL2_CORE_WARN("Slang: {}", (const char*)diagnostics->getBufferPointer());
            }

            const uint8_t* shaderData =(uint8_t*)code->getBufferPointer();

            size_t shaderByteSize = code->getBufferSize();

            CompilationResultData::ShaderCode* shaderCode = nullptr;

            if (IsVertexStage(i, entryPointCount))
            {
                compilationResultData.vertexShaderCode.ptr =( uint8_t*)workerArena->Alloc(shaderByteSize, alignof(uint8_t));
                compilationResultData.vertexShaderCode.size = shaderByteSize;
                shaderCode = &compilationResultData.vertexShaderCode;
            }
            else if (IsFragmentStage(i, entryPointCount))
            {
                compilationResultData.fragmentShaderCode.ptr = (uint8_t*)workerArena->Alloc(shaderByteSize, alignof(uint8_t));
                compilationResultData.fragmentShaderCode.size = shaderByteSize;
                shaderCode = &compilationResultData.fragmentShaderCode;
            }
            else if (IsComputeStage(i, entryPointCount))
            {
                compilationResultData.computeShaderCode.ptr = (uint8_t*)workerArena->Alloc(shaderByteSize, alignof(uint8_t));
                compilationResultData.computeShaderCode.size = shaderByteSize;
                shaderCode = &compilationResultData.computeShaderCode;
            }

            if (shaderCode == nullptr)
            {
                HBL2_CORE_WARN("Slang: Unknown entry point");
                continue;
            }

            std::memcpy(shaderCode->ptr, shaderData, shaderByteSize);

            // Write cache.
            std::ofstream out(cachedPath, std::ios::out | std::ios::binary);
            if (out.is_open())
            {
                out.write(reinterpret_cast<const char*>(shaderCode->ptr), shaderCode->size);
                out.flush();
            }
        }

        if (!compilationResultData.IsValid())
        {
            HBL2_CORE_ERROR("Slang: Shader compiled to empty SPIR-V");
            return {};
        }

        // Reflection.
        if (outReflectionData != nullptr)
        {
            *outReflectionData = ShaderReflector::Reflect(linkedProgram, shaderPath.string());
        }

        return compilationResultData;
    }

    bool ShaderUtilities::Reflect(const std::string& shaderFilePath, ShaderReflectionData* outReflectionData, bool attachLightingModules)
    {
        HBL2_FUNC_PROFILE();

        // https://docs.shader-slang.org/en/stable/coming-from-glsl.html

        GraphicsAPI target = Renderer::Instance->GetAPI();
        RendererType rendererType = Renderer::Instance->GetRendererType();

        const char* lightingProvider;

        switch (rendererType)
        {
        case RendererType::FORWARD:
            lightingProvider = "lighting_forward";
            break;
        case RendererType::FORWARD_PLUS:
            lightingProvider = "lighting_forward_plus";
            break;
        case RendererType::CUSTOM:
            lightingProvider = "lighting_custom";
            break;
        }

        std::filesystem::path shaderPath = shaderFilePath;

        const auto& workingDir = Project::GetProjectDirectory().parent_path();
        const std::string modulesDir = (workingDir / "assets" / "shaders").string();
        const char* searchPaths[] = { modulesDir.c_str() };

        uint32_t workerIndex = JobSystem::Get().GetWorkerIndex();

        // Target description.
        slang::TargetDesc targetDesc = {};

        // NOTE: We use the vulkan backend for reflection even on metal in order to preserve descriptor set bindings.
        // Otherwise they get flattened to one set and the reflection code later does not work.
        switch (target)
        {
        case GraphicsAPI::VULKAN:
        case GraphicsAPI::METAL:
            // https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/a2-01-spirv-target-specific.html
            targetDesc.format = SLANG_SPIRV;
            targetDesc.flags = SLANG_TARGET_FLAG_GENERATE_SPIRV_DIRECTLY;
            targetDesc.profile = g_SLangGlobalSessions[workerIndex]->findProfile("spirv_1_3");
            break;
        default:
            HBL2_CORE_FATAL("Unsupported graphics backend!");
            exit(-1);
        }

        // Session description.
        slang::SessionDesc sessionDesc = {};
        sessionDesc.searchPaths = searchPaths;
        sessionDesc.searchPathCount = 1;
        sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
        
        // https://docs.shader-slang.org/en/latest/external/slang/docs/user-guide/08-compiling.html
        
        std::array<slang::CompilerOptionEntry, 4> options;
        
        switch (target)
        {
        case GraphicsAPI::VULKAN:
        case GraphicsAPI::METAL:
            {
                options[0] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::EmitSpirvDirectly,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 },
                };
                options[1] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::VulkanUseEntryPointName,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 },
                };
                options[2] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::MatrixLayoutColumn,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = 1 }
                };
                options[3] = slang::CompilerOptionEntry
                {
                    .name = slang::CompilerOptionName::Optimization,
                    .value = { .kind = slang::CompilerOptionValueKind::Int, .intValue0 = SlangOptimizationLevel::SLANG_OPTIMIZATION_LEVEL_DEFAULT }
                };
                
                break;
            }
        default:
            HBL2_CORE_FATAL("Unsupported graphics backend!");
            exit(-1);
        }
        
        sessionDesc.targets = &targetDesc;
        sessionDesc.targetCount = 1;
        
        sessionDesc.compilerOptionEntries = options.data();
        sessionDesc.compilerOptionEntryCount = options.size();
        
        Slang::ComPtr<slang::ISession> session;
        if (SLANG_FAILED(g_SLangGlobalSessions[workerIndex]->createSession(sessionDesc, session.writeRef())))
        {
            HBL2_CORE_ERROR("Slang: Failed to create session");
            return false;
        }

        // Module.
        std::string shaderSource = ReadFile(shaderFilePath);

        Slang::ComPtr<slang::IBlob> diagnostics;
        Slang::ComPtr<slang::IModule> slangModule;
        slangModule = session->loadModuleFromSourceString(shaderPath.filename().stem().string().c_str(), shaderFilePath.c_str(), shaderSource.c_str(), diagnostics.writeRef());

        if (diagnostics)
        {
            HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics->getBufferPointer());
            diagnostics = nullptr;
        }

        if (!slangModule)
        {
            HBL2_CORE_ERROR("Slang: Failed to load shader module");
            return false;
        }

        // Load common module.
        Slang::ComPtr<slang::IModule> commonModule;
        Slang::ComPtr<slang::IBlob> diagnostics0;
        commonModule = session->loadModule("common", diagnostics0.writeRef());

        if (diagnostics0)
        {
            HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics0->getBufferPointer());
            diagnostics0 = nullptr;
        }

        if (!commonModule)
        {
            HBL2_CORE_ERROR("Slang: Failed to load shader module");
            return {};
        }

        // Load common lighting module if needed.
        Slang::ComPtr<slang::IModule> lightingCommonModule;
        if (attachLightingModules)
        {
            Slang::ComPtr<slang::IBlob> diagnostics1;
            lightingCommonModule = session->loadModule("lighting_common", diagnostics1.writeRef());

            if (diagnostics1)
            {
                HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics1->getBufferPointer());
                diagnostics1 = nullptr;
            }

            if (!lightingCommonModule)
            {
                HBL2_CORE_ERROR("Slang: Failed to load shader module");
                return false;
            }
        }

        // Load lighting provider module if needed.
        Slang::ComPtr<slang::IModule> lightingProviderModule;
        if (attachLightingModules)
        {
            Slang::ComPtr<slang::IBlob> diagnostics2;
            lightingProviderModule = session->loadModule(lightingProvider, diagnostics2.writeRef());

            if (diagnostics2)
            {
                HBL2_CORE_WARN("Slang diagnostics: {}", (const char*)diagnostics2->getBufferPointer());
                diagnostics2 = nullptr;
            }

            if (!lightingProviderModule)
            {
                HBL2_CORE_ERROR("Slang: Failed to load shader module");
                return false;
            }
        }

        // Entry points.
        SlangInt32 entryPointCount = slangModule->getDefinedEntryPointCount();
        if (entryPointCount == 0)
        {
            HBL2_CORE_ERROR("Slang: No entry points found in shader source");
            return false;
        }

        StaticDArray<Slang::ComPtr<slang::IEntryPoint>, 6> entryPoints;
        for (SlangInt32 i = 0; i < entryPointCount; ++i)
        {
            Slang::ComPtr<slang::IEntryPoint> ep;
            slangModule->getDefinedEntryPoint(i, ep.writeRef());
            entryPoints.push_back(std::move(ep));
        }

        // Composite + link.
        StaticDArray<slang::IComponentType*, 6> components;
        components.push_back(slangModule);

        if (attachLightingModules)
        {
            components.push_back(lightingCommonModule);
            components.push_back(lightingProviderModule);
        }

        for (auto& ep : entryPoints)
        {
            components.push_back(ep.get());
        }

        Slang::ComPtr<slang::IComponentType> linkedProgram;
        if (SLANG_FAILED(session->createCompositeComponentType(components.data(), (SlangInt)components.size(), linkedProgram.writeRef(), diagnostics.writeRef())))
        {
            if (diagnostics)
            {
                HBL2_CORE_ERROR("Slang link error: {}", (const char*)diagnostics->getBufferPointer());
            }

            HBL2_CORE_ERROR("Slang: Failed to link shader program");
            return false;
        }

        *outReflectionData = ShaderReflector::Reflect(linkedProgram, shaderFilePath);

        return true;
    }

    std::filesystem::path ShaderUtilities::GetCacheDirectory(GraphicsAPI target, RendererType rendererType)
    {
        const auto& workingDirectory = Project::GetAssetDirectory().parent_path().parent_path();
        
        const char* renderer;

        switch (rendererType)
        {
        case RendererType::FORWARD:
            renderer = "forward";
            break;
        case RendererType::FORWARD_PLUS:
            renderer = "forward_plus";
            break;
        case RendererType::CUSTOM:
            renderer = "custom";
            break;
        }

        switch (target)
        {
        case GraphicsAPI::VULKAN:
            return workingDirectory / "assets" / "cache" / "shader" / renderer / "vulkan";
        case GraphicsAPI::METAL:
            return workingDirectory / "assets" / "cache" / "shader" / renderer / "metal";
        default:
            HBL2_CORE_ASSERT(false, "Unsupported graphics backend!");
            return "";
        }
    }

    void ShaderUtilities::CreateCacheDirectoryIfNeeded(GraphicsAPI target, RendererType rendererType)
    {
        const auto& cacheDirectory = GetCacheDirectory(target, rendererType);

        if (!std::filesystem::exists(cacheDirectory))
        {
            std::filesystem::create_directories(cacheDirectory);
        }
    }

    bool ShaderUtilities::IsVertexStage(int64_t entryPointIndex, int32_t entryPointCount)
    {
        return entryPointCount == 2 && entryPointIndex == 0;
    }

    bool ShaderUtilities::IsFragmentStage(int64_t entryPointIndex, int32_t entryPointCount)
    {
        return entryPointCount == 2 && entryPointIndex == 1;
    }

    bool ShaderUtilities::IsComputeStage(int64_t entryPointIndex, int32_t entryPointCount)
    {
        return entryPointCount == 1 && entryPointIndex == 0;
    }
}
