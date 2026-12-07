#pragma once
#include "JsonManager.h"
#include "Transform.h" // Transform型を定義しているヘッダーに変更

// =========================================
// TransformのJSON変換
// =========================================
#define TRANSFORM_FIELDS(X) \
    X("scale", scale)       \
    X("rotate", rotate)     \
    X("translate", translate)

namespace TuboEngine {
    TUBO_JSON_DEFINE(Transform, TRANSFORM_FIELDS)
}