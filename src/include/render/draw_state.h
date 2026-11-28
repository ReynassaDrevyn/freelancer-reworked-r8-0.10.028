#pragma once

#include <cstdint>

// Bounded snapshots for one explicitly marked scene draw.
// RP11's legacy fixed-function draw consumes two texture stages.
enum class ERpDrawStageRole : uint8_t { Unclassified, Base, Emissive, Environment };

struct FRpDrawStage {
    int colorOp = 0;
    int texCoord = 0;
    bool textureBound = false;
    ERpDrawStageRole role = ERpDrawStageRole::Unclassified;
};

struct FRpDrawnStage {
    uint32_t color[3]{}, alpha[3]{}, texCoord = 0, transform = 0;
    uint64_t textureId = 0; // Session-local texture identity, paired with the view format.
    uint32_t viewFormat = 0, viewDimension = 0, mipLevels = 0;
    bool viewBound = false;
};

struct FRpDrawnCall {
    uint64_t index = 0, shaderKey = 0;
    char material[48]{};
    uint32_t materialCrc = 0;
    float diffuse[4]{}, emissive[4]{};
    FRpDrawnStage stages[2]{};
    uint8_t srcBlend = 0, destBlend = 0, blendOp = 0, writeMask = 0, depthFunc = 0;
    bool stage1 = false, modernLighting = false, shadowPass = false;
    bool blend = false, depth = false, depthWrite = false, stencil = false;
};

struct FRpDrawnSample {
    FRpDrawnCall call, preceding;
};

struct FRpDrawMaterial {
    char name[48]{};
    char overrideName[48]{};
    uint32_t crc = 0;
    uint16_t firstDraw = 0, drawCount = 0;
    bool emissiveTexture = false;
    bool emissiveColor = false;
    FRpDrawStage stages[2]{};
};

struct FRpDrawPart {
    char name[48]{};
    int lod = -1, rank = -1;
    uint32_t flags = 0;
    bool culled = false;
    bool pickUsedDistance = false;
    float eyeDepth = 0, pickDistance = 0;
    float ranges[9]{};
    uint32_t rangeCount = 0, materialCount = 0;
    bool rangesTruncated = false, materialsTruncated = false;
    FRpDrawMaterial materials[24]{};
};

struct FRpDrawObject {
    uint32_t id = 0, archetypeId = 0;
    char archetype[48]{};
    float distance = 0;
    bool target = false, visited = false, submitted = false, partsTruncated = false;
    uint32_t partCount = 0;
    FRpDrawPart parts[24]{};
};

struct FPlaytestDrawState {
    char cameraMode[24]{};
    bool modern = false;
    float horizontalFov = 0, verticalFov = 0;
    float objectDetail = 0, detailDistance = 1;
    uint32_t objectCount = 0;
    FRpDrawObject objects[4]{};
    uint16_t drawnCount = 0;
    bool drawnTruncated = false;
    FRpDrawnSample drawn[384]{};
};
