#pragma once
#include "JsonManager.h"
#include "ReticleData.h"
#include <cmath>

// JSONファイルのパス
inline constexpr char kReticleJsonPath[] = "Resources/Reticle.json";

// JSON全体のデータ
struct ReticleDataJsonFormat {
    // 初期値
    ReticleData defaultData;
    // 最新値
    ReticleData currentData;
};

// レティクルのパラメータJSON読み込みクラス
class ReticleDataJson {
public:
    // JSON読み込み
    // ファイルや default が無いときは、渡された data をそのまま default として扱う
    bool Load(ReticleData& data);

    // JSON保存
    // 最新値(current)というパラメータ生成、保存する
    bool Save(const ReticleData& data);
    // JSON全体を保存
    bool SaveJson();

    // 初期値(default)に戻す
    bool Reset(ReticleData& data);

    // 最新値が存在するか
    bool HasCurrent() const {
        return hasCurrent_;
    }
private:
    // JSON全体のデータ
    ReticleDataJsonFormat jsonData_{};
    // JSONに最新値が存在するか
    bool hasCurrent_ = false;
private:
    // ReticleDataを丸めたJSONに変換
    static TuboEngine::JsonManager::Json ToRoundedJson(const ReticleData& data);
    // 小数点以下3桁に丸める
    // 戻り値はdoubleにする
    static double Round3(float value) { return std::round(static_cast<double>(value) * 1000.0) / 1000.0; }
    static float Round3f(float value) { return static_cast<float>(Round3(value)); }
};

// =========================================
// レティクルデータのJSON変換
// =========================================
#define RETICLE_DATA_FIELDS(X)              \
    X("center", center)                     \
    X("innerradius", innerradius)           \
    X("innerthickness", innerthickness)     \
    X("crosssize", crosssize)               \
    X("crossthickness", crossthickness)     \
    X("gaugeradius", gaugeradius)           \
    X("gaugethickness", gaugethickness)     \
    X("gap", gap)                           \
    X("arrowsize", arrowsize)               \
    X("segment", segment)                   \
    X("followspeed", followspeed)           \
    X("outlinewidth", outlinewidth)         \
    X("basecolor", basecolor)               \
    X("trackcolor", trackcolor)             \
    X("outlinecolor", outlinecolor)         \
    X("meleecolor", meleecolor)             \
    X("rangedcolor", rangedcolor)           \
    X("shieldcolor", shieldcolor)           \
    X("boostercolor", boostercolor)         \
    X("movespeed", movespeed)               \
    X("lockonspeed", lockonspeed)           \
    X("bracketradius", bracketradius)       \
    X("bracketlength", bracketlength)       \
    X("bracketthickness", bracketthickness) \
    X("screenmargin", screenmargin)         \
    X("lockoncolor", lockoncolor)           \
    X("rangedthickness", rangedthickness)   \
    X("rangedreadycolor", rangedreadycolor) \
    X("rangedchargecolor", rangedchargecolor) \
    X("rangedfullcolor", rangedfullcolor)   \
    X("rangedcooldowncolor", rangedcooldowncolor)

TUBO_JSON_DEFINE(ReticleData, RETICLE_DATA_FIELDS)

// =========================================
// JSON全体の変換
// =========================================
#define RETICLE_JSON_FIELDS(X) \
    X("default", defaultData)  \
    X("current", currentData)

TUBO_JSON_DEFINE(ReticleDataJsonFormat, RETICLE_JSON_FIELDS)
