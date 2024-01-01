#include "Engine/Graphics.hpp"

#include "Engine/Log.hpp"
#include "Engine/Guard.hpp"
#include "Engine/Window.hpp"
#include "Engine/File.hpp"
#include "Engine/Profiler.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_resize.h>
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <cstring>
#include <fstream>
#include <sstream>

#include "Engine/Graphics.serial.hpp"
#include <cereal/archives/json.hpp>

void Material::CreatePipeline()
{
    const auto& shader = m_shader.GetData<Shader>();
    const char* shaderSrc = shader.GetSource().c_str();

    // Setup
    PipelineInfo pipelineInfo;

    pipelineInfo.numRenderTargets = 1;
    pipelineInfo.rtFormats[0] = Graphics::GetColorBufferFormat();
    pipelineInfo.dsFormat = Graphics::GetDepthBufferFormat();

    pipelineInfo.geomTopology = GeomTopology::TRIANGLES;
    pipelineInfo.faceCull = FaceCull::CCW;
    pipelineInfo.enableDepth = true;

    ShaderInfo shaderInfo;

    ShaderHandle vShader;
    shaderInfo.shaderType = ShaderType::VERTEX;
    shaderInfo.source = shaderSrc;
    Graphics::CreateShader(shaderInfo, vShader);

    ShaderHandle pShader;
    shaderInfo.shaderType = ShaderType::PIXEL;
    shaderInfo.source = shaderSrc;
    Graphics::CreateShader(shaderInfo, pShader);

    LayoutElement layoutElems[] =
    {
        LayoutElement { 0, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 1, 0, 4, ValueType::FLOAT32, false },
        LayoutElement { 2, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 3, 0, 3, ValueType::FLOAT32, false },
        LayoutElement { 4, 0, 2, ValueType::FLOAT32, false }
    };

    pipelineInfo.layoutElements = layoutElems;
    pipelineInfo.numElements = 5;

    pipelineInfo.vs = vShader;
    pipelineInfo.ps = pShader;

    Graphics::CreatePipeline(pipelineInfo, m_pipeline);

    BufferInfo cbInfo;
    cbInfo.strideBytes = sizeof(Mat4);
    cbInfo.usage = UsageFlags::DYNAMIC;
    cbInfo.bindFlags = BindFlags::UNIFORM_BUFFER;
    cbInfo.cpuAccessFlags = CpuAccessFlags::WRITE;

    Graphics::CreateBuffer(cbInfo, m_cbuffer);

    Graphics::SetStaticVariable(m_pipeline, ShaderType::VERTEX, "Constants", m_cbuffer);

    //ShaderResourceBinding srb;
    //s_pipeline.CreateShaderResourceBinding(&srb, true);
}

void Material::Bind(const Mat4& viewProj, const Mat4& model) const
{
    Graphics::SetPipeline(m_pipeline);

    Mat4 data[] = { viewProj, model };

    BufferData vpData;
    vpData.dataSize = sizeof(Mat4) * 2;
    vpData.pData = data;
    Graphics::UpdateBuffer(m_cbuffer, vpData);
}

void Mesh::Submit()
{
    List<Vertex> vertices;
    vertices.Resize(m_vertices.Count());

    for (SizeType i = 0; i < vertices.Count(); i++)
    {
        auto& v = vertices[i];
        v.position = m_vertices[i];
        v.color = m_colors[i];
        v.normal = m_normals[i];
        v.tangent = m_tangents[i];
        v.uv = m_uvs[i];
    }

    BufferInfo vbInfo;
    vbInfo.strideBytes = sizeof(Vertex);
    vbInfo.usage = UsageFlags::IMMUTABLE;
    vbInfo.bindFlags = BindFlags::VERTEX_BUFFER;

    BufferData vbData;
    vbData.pData = vertices.Data();
    vbData.dataSize = vertices.Count() * sizeof(Vertex);

    Graphics::CreateBuffer(vbInfo, vbData, vbuffers);

    BufferInfo ibInfo;
    ibInfo.usage = UsageFlags::IMMUTABLE;
    ibInfo.bindFlags = BindFlags::INDEX_BUFFER;

    BufferData ibData;
    ibData.pData = m_triangles.Data();
    ibData.dataSize = m_triangles.Count() * sizeof(i32);

    Graphics::CreateBuffer(ibInfo, ibData, ibuffer);
}

void Mesh::Draw() const
{
    const u64 offset = 0;
    BufferHandle pBuffs[] = { vbuffers };
    Graphics::SetVertexBuffers(0, 1, pBuffs, &offset);
    Graphics::SetIndexBuffer(ibuffer, 0);

    //Graphics::CommitShaderResources(srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    DrawIndexedAttribs attribs;
    attribs.indexType = ValueType::UINT32;
    attribs.numIndices = m_triangles.Count();
    Graphics::DrawIndexed(attribs);
}

template<>
bool ResourceData<Shader>::Load(const String& filename, Shader& data)
{
    std::ifstream is(File::GetPath(filename));
    if (is.fail())
        return false;

    std::stringstream ss;
    ss << is.rdbuf();

    data.SetSource(ss.str());

    return true;
}

template<>
bool ResourceData<Shader>::Save(const String& filename, const Shader& data)
{
    return false;
}

template<>
bool ResourceData<Texture>::Load(const String& filename, Texture& data)
{
    stbi_set_flip_vertically_on_load(true);
    auto pData = stbi_load(File::GetPath(filename).c_str(), &data.width, &data.height, &data.channels, 4);
    if (pData == nullptr)
        return false;

    data.channels = 4;
    data.depth = 1;

    data.pixels.Resize((i64)data.width * (i64)data.height * 4);
    memcpy(data.pixels.Data(), pData, data.pixels.Count());
    stbi_image_free(pData);

    return true;
}

template<>
bool ResourceData<Texture>::Save(const String& filename, const Texture& data)
{
    return false;
}

template<>
bool ResourceData<Material>::Load(const String& filename, Material& data)
{
    data.m_shader = Resource::Create<Shader>("[assets]/Environment/Shaders/Simple.shader");
    data.CreatePipeline();

    return true;
}

template<>
bool ResourceData<Material>::Save(const String& filename, const Material& data)
{
    return false;
}

static Mat4 AssimpMat4(const aiMatrix4x4& m)
{
    Mat4 mm = Mat4::Identity();
    for (u32 i = 0; i < 4; ++i)
        for (u32 j = 0; j < 4; ++j)
            mm[i][j] = m[i][j];
    return mm;
}

static void AssimpLoadNode(const aiScene* pScene, const aiNode* pNode, Mesh& data)
{
    for (SizeType i = 0; i < pNode->mNumChildren; ++i)
    {
        auto pChild = pNode->mChildren[i];
        AssimpLoadNode(pScene, pChild, data);
    }

    if (pNode->mNumMeshes == 0)
        return;

    ENGINE_ASSERT(pNode->mNumMeshes == 1 && "Only single meshes supported!");

    List<Vec3> vertices;
    List<Vec4> colors;
    List<Vec3> normals;
    List<Vec3> tangents;
    List<Vec2> uvs;

    List<u32> triangles;

    ENGINE_ASSERT(pNode->mNumMeshes == 1, "Too many meshes!");
    for (SizeType m = 0; m < pNode->mNumMeshes; ++m)
    {
        auto pMesh = pScene->mMeshes[pNode->mMeshes[m]];

        //if (pScene->HasMaterials())
        //{
        //    mesh.materialIdx = pMesh->mMaterialIndex;
        //}

        // Extract vertex data
        
        
        vertices.Resize(pMesh->mNumVertices);
        colors.Resize(pMesh->mNumVertices);
        normals.Resize(pMesh->mNumVertices);
        tangents.Resize(pMesh->mNumVertices);
        uvs.Resize(pMesh->mNumVertices);

        for (SizeType v = 0; v < pMesh->mNumVertices; ++v)
        {
            auto& vert = vertices[v];

            const auto& p = pMesh->mVertices[v];
            vert = Vec3(p.x, p.y, p.z);

            if (pMesh->HasNormals())
            {
                auto& norm = normals[v];

                const auto& n = pMesh->mNormals[v];
                norm = Vec3(n.x, n.y, n.z);
            }

            if (pMesh->HasTangentsAndBitangents())
            {
                auto& tang = tangents[v];

                const auto& t = pMesh->mTangents[v];
                tang = Vec3(t.x, t.y, t.z);

                //const auto& bt = pMesh->mBitangents[v];
                //bitn = Vec4(bt.x, bt.y, bt.z, 0.0f);
            }

            if (pMesh->HasTextureCoords(0))
            {
                auto& uv = uvs[v];

                const auto& tc = pMesh->mTextureCoords[0][v];
                uv = Vec2(tc.x, tc.y);
            }

            if (pMesh->HasVertexColors(0))
            {
                auto& color = colors[v];

                const auto& c = pMesh->mColors[0][v];
                color = Vec4(c.r, c.g, c.b, c.a);
            }
        }

        // Extract bone data
        //if (pMesh->HasBones())
        //{
        //    for (u32 b = 0; b < pMesh->mNumBones; ++b)
        //    {
        //        const auto pBone = pMesh->mBones[b];
        //
        //        ModelData::Bone bone;
        //        bone.idx = b;
        //        bone.offset = AssimpMat4(pBone->mOffsetMatrix);
        //        mesh.armature.bones.insert(std::make_pair(pBone->mName.C_Str(), bone));
        //
        //        for (u32 w = 0; w < pBone->mNumWeights; w++)
        //        {
        //            const auto& weight = pBone->mWeights[w];
        //            auto& vert = mesh.vertices[weight.mVertexId];
        //
        //            for (u32 i = 0; i < 4; ++i)
        //            {
        //                if (vert.bones[i] != -1 && vert.weights[i] > weight.mWeight)
        //                    continue;
        //
        //                vert.bones[i] = (f32)b;
        //                vert.weights[i] = weight.mWeight;
        //                break;
        //            }
        //        }
        //    }
        //}

        triangles.Resize(pMesh->mNumFaces * 3);

        for (SizeType f = 0; f < pMesh->mNumFaces; ++f)
        {
            const auto& face = pMesh->mFaces[f];
            ENGINE_ASSERT(face.mNumIndices == 3 && "Only triangles are supported!");

            SizeType idx = f * 3;
            triangles[idx + 0] = face.mIndices[0];
            triangles[idx + 1] = face.mIndices[1];
            triangles[idx + 2] = face.mIndices[2];
        }

        //data.meshes.emplace_back(mesh);
        data = Mesh(vertices, colors, normals, tangents, uvs, triangles);
    }
}

static void AssimpCalcHierarchy(const aiScene* pScene, HashMap<String, Mat4>& matrices, f32 animTime, aiNode* pNode, const aiMatrix4x4& parent)
{
    /*String name = pNode->mName.C_Str();

    const aiAnimation* pAnimation = pScene->mAnimations[0];

    aiMatrix4x4 transform = pNode->mTransformation;

    const aiNodeAnim* pNodeAnim = FindNodeAnim(pAnimation, name);

    if (pNodeAnim)
    {
        // Interpolate scaling and generate scaling transformation matrix
        aiVector3D scale;
        //CalcInterpolatedScaling(Scaling, AnimationTime, pNodeAnim);
        //Matrix4f ScalingM;
        //ScalingM.InitScaleTransform(Scaling.x, Scaling.y, Scaling.z);

        // Interpolate rotation and generate rotation transformation matrix
        aiQuaternion rotation;
        //CalcInterpolatedRotation(RotationQ, AnimationTime, pNodeAnim);
        //Matrix4f RotationM = Matrix4f(RotationQ.GetMatrix());

        // Interpolate translation and generate translation transformation matrix
        aiVector3D translation;
        //CalcInterpolatedPosition(Translation, AnimationTime, pNodeAnim);
        //Matrix4f TranslationM;
        //TranslationM.InitTranslationTransform(Translation.x, Translation.y, Translation.z);

        // Combine the above transformations
        //transform = TranslationM * RotationM * ScalingM;
    }

    aiMatrix4x4 global = parent * transform;

    matrices[name] = m_GlobalInverseTransform * GlobalTransformation * m_BoneInfo[BoneIndex].BoneOffset;

    for (SizeType i = 0; i < pNode->mNumChildren; i++) {
        Assimp_CalcHierarchy(pScene, matrices, animTime, pNode->mChildren[i], global);
    }*/
}

//static bool AssimpLoadTextureResource(const String& filename, const aiScene* pScene, const aiMaterial* pMaterial, aiTextureType type, Resource<TextureData>& resource)
//{
//    int numTextures = pMaterial->GetTextureCount(type);
//    if (numTextures == 0)
//        return false;
//
//    aiString textureName;
//    if (pMaterial->Get(AI_MATKEY_TEXTURE(type, 0), textureName) != aiReturn_SUCCESS)
//        return false;
//
//    if (auto texture = pScene->GetEmbeddedTexture(textureName.C_Str()))
//    {
//        resource = Resource<TextureData>(filename + "/" + textureName.C_Str(), ResourceStorage::MEMORY);
//        TextureData data;
//
//        stbi_set_flip_vertically_on_load(true);
//        auto pData = stbi_load_from_memory((stbi_uc*)texture->pcData, texture->mWidth * sizeof(aiTexel), &data.width, &data.height, &data.channels, 4);
//        if (pData == nullptr)
//            return false;
//
//        data.channels = 4;
//        data.pixels.resize((i64)data.width * (i64)data.height * 4);
//        memcpy(data.pixels.data(), pData, data.pixels.size());
//        stbi_image_free(pData);
//
//        return resource.Load(&data);
//    }
//
//    resource = Resource<TextureData>(textureName.C_Str(), ResourceStorage::DISK);
//    return true;
//}

template<>
bool ResourceData<Mesh>::Load(const String& filename, Mesh& data)
{
    // Create an instance of the Importer class
    Assimp::Importer importer;
    importer.SetPropertyInteger(AI_CONFIG_PP_SLM_VERTEX_LIMIT, 65536);

    // And have it read the given file with some example postprocessing
    // Usually - if speed is not the most important aspect for you - you'll
    // probably to request more postprocessing than we do in this example.
    const aiScene* pScene = importer.ReadFile(File::GetPath(filename),
        aiProcess_CalcTangentSpace |
        aiProcess_Triangulate |
        aiProcess_JoinIdenticalVertices |
        aiProcess_GenSmoothNormals |
        aiProcess_SplitLargeMeshes |
        //aiProcess_ValidateDataStructure |
        aiProcess_ImproveCacheLocality |
        aiProcess_RemoveRedundantMaterials |
        aiProcess_OptimizeMeshes |
        //aiProcess_OptimizeGraph |
        aiProcess_SortByPType);

    // If the import failed, report it
    if (pScene == nullptr)
    {
        Log::Error(importer.GetErrorString());
        return false;
    }

    // Extract material data
    //if (pScene->HasMaterials())
    //{
    //    data.materials.resize(pScene->mNumMaterials);
    //    for (SizeType i = 0; i < pScene->mNumMaterials; ++i)
    //    {
    //        const auto pMaterial = pScene->mMaterials[i];
    //        auto& material = data.materials[i];
    //
    //        aiColor3D c(1.f, 1.f, 1.f);
    //        if (pMaterial->Get(AI_MATKEY_COLOR_DIFFUSE, c) == aiReturn_SUCCESS)
    //            material.diffuse = Vec4(c.r, c.g, c.b, 1.0f);
    //
    //        // Load textures
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE, material.albedoMap))
    //        //    Log::Warning("Failed to load albedo texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_NORMALS, material.normalMap))
    //        //    Log::Warning("Failed to load normal texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_METALNESS, material.metallicMap))
    //        //    Log::Warning("Failed to load metallic texture from model: {}", filename);
    //        //
    //        // TODO: texture name is the same as aiTextureType_METALNESS
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_DIFFUSE_ROUGHNESS, material.roughnessMap))
    //        //    Log::Warning("Failed to load roughness texture from model: {}", filename);
    //        //
    //        //if (!AssimpLoadTextureResource(filename, pScene, pMaterial, aiTextureType_AMBIENT_OCCLUSION, material.aoMap))
    //        //    Log::Warning("Failed to load AO texture from model: {}", filename);
    //    }
    //}

    //if (pScene->HasAnimations())
    //{
    //    aiMatrix4x4 rootInvMatrix = pScene->mRootNode->mTransformation;
    //    rootInvMatrix = rootInvMatrix.Inverse();
    //
    //    data.animations.resize(pScene->mNumAnimations);
    //    for (SizeType i = 0; i < pScene->mNumAnimations; ++i)
    //    {
    //        const auto pAnim = pScene->mAnimations[i];
    //        auto& anim = data.animations[i];
    //
    //        for (SizeType j = 0; j < pAnim->mNumChannels; ++j)
    //        {
    //            const auto pChannel = pAnim->mChannels[j];
    //            std::vector<Mat4> keyframes;
    //            anim.keyframes.insert(std::make_pair(pChannel->mNodeName.C_Str(), keyframes));
    //        }
    //
    //        /*f32 time = 0.f;
    //        bool baking = true;
    //        while (baking)
    //        {
    //            f32 tps = pAnim->mTicksPerSecond != 0 ? pAnim->mTicksPerSecond : 25.0f;
    //            f32 ticks = time * tps;
    //            f32 animTime = glm::mod(ticks, (f32)pAnim->mDuration);
    //
    //            std::unordered_map<String, glm::mat4> matrices;
    //            Assimp_CalcHierarchy(pScene, matrices, animTime, pScene->mRootNode, pScene->mRootNode->mTransformation);
    //
    //            for (const auto& it : matrices)
    //            {
    //                auto it2 = anim.keyframes.find(it.first);
    //                assert(it2 != anim.keyframes.end() && "");
    //                it2->second.emplace_back(it.second);
    //            }
    //        }*/
    //    }
    //}

    // Now we can access the file's contents.
    auto pNode = pScene->mRootNode;
    AssimpLoadNode(pScene, pNode, data);

    data.Submit();

    // We're done. Everything will be cleaned up by the importer destructor
    return true;
}

template<>
bool ResourceData<Mesh>::Save(const String& filename, const Mesh& data)
{
    return false;
}