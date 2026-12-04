#pragma once
#include "JsonManager.h"
#include "EquipmentData.h"
#include "TransformJson.h"

// JSONファイルのパス
inline constexpr char kEquipmentJsonPath[] = "Resources/Equipment.json";

// JSON全体のデータ
struct EquipmentDataJsonFormat {
    // 初期値
    EquipmentData defaultData;
    // 最新値
    EquipmentData currentData;
};

// 装備データのJSON読み込みクラス
class EquipmentDataJson {
public:
    // JSON読み込み
    bool Load(EquipmentData& data);

    // JSON保存
    // 最新値(current)というパラメータ生成、保存する
    bool Save(const EquipmentData& data);
    // JSON全体を保存
    bool SaveJson();

    // 初期値(default)に戻す
    bool Reset(EquipmentData& data);

    // 最新値が存在するか
    bool HasCurrent() const {
        return hasCurrent_;
    }
private:
    // JSON全体のデータ
    EquipmentDataJsonFormat jsonData_{};
    // JSONに最新値が存在するか
    bool hasCurrent_ = false;
private:
    // EquipmentDataを丸めたJSONに変換
    static TuboEngine::JsonManager::Json ToRoundedJson(const EquipmentData& data);
    // 小数点以下3桁に丸める
    // 戻り値はdoubleにする
    static double Round3(float value) { return std::round(static_cast<double>(value) * 1000.0) / 1000.0; }
};

// =========================================
// シールドデータのJSON変換
// =========================================
#define SHIELD_FIELDS(X)            \
    X("shield", shield)             \
    X("maxshield", maxshield)       \
    X("rechargetime", rechargetime) \
    X("rechargerate", rechargerate) \
    X("isvisible", isvisible)       \
    X("offset", offset)

TUBO_JSON_DEFINE(ShieldData, SHIELD_FIELDS)

// =========================================
// 攻撃共通データのJSON変換
// =========================================
#define ATTACK_FIELDS(X)             \
    X("damage", damage)              \
    X("maxdamage", maxdamage)        \
    X("attackinterval", attackinterval) \
    X("startupframes", startupframes)   \
    X("activeframes", activeframes)     \
    X("recoveryframes", recoveryframes)

TUBO_JSON_DEFINE(AttackData, ATTACK_FIELDS)

// =========================================
// 近距離攻撃データのJSON変換
// =========================================
#define MELEE_ATTACK_FIELDS(X) \
    X("attack", attack)        \
    X("transform", transform)

TUBO_JSON_DEFINE(MeleeAttackData, MELEE_ATTACK_FIELDS)

// =========================================
// 遠距離攻撃データのJSON変換
// =========================================
#define RANGED_ATTACK_FIELDS(X) \
    X("attack", attack)         \
    X("transform", transform)   

TUBO_JSON_DEFINE(RangedAttackData, RANGED_ATTACK_FIELDS)

// =========================================
// 装備データのJSON変換
// =========================================
inline void to_json(nlohmann::json& j, const EquipmentData& value) {
    j = nlohmann::json::object();

    j["shield"] = value.shield;
    j["attack"]["melee"] = value.melee;
    j["attack"]["ranged"] = value.ranged;
}

inline void from_json(const nlohmann::json& j, EquipmentData& value) {
    TuboEngine::JsonManager::Read(j, "shield", value.shield);

    if (j.contains("attack")) {
        TuboEngine::JsonManager::Read(
            j["attack"], "melee", value.melee
        );

        TuboEngine::JsonManager::Read(
            j["attack"], "ranged", value.ranged
        );
    }
}

// =========================================
// JSON全体の変換
// =========================================
#define EQUIPMENT_JSON_FIELDS(X) \
    X("default", defaultData) \
    X("current", currentData)

TUBO_JSON_DEFINE(EquipmentDataJsonFormat, EQUIPMENT_JSON_FIELDS)