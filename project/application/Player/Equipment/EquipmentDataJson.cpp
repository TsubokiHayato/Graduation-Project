#include "EquipmentDataJson.h"

using namespace TuboEngine;

// =============================================================================
// JSON読み込み
// =============================================================================
bool EquipmentDataJson::Load(EquipmentData& data) {
    JsonManager::Json json;
    // ファイルを読み込む
    if (!JsonManager::Load(kEquipmentJsonPath, json)) {
        return false;
    }

    // まずdefaultを読み込む
    EquipmentData defaultData{};

    if (!JsonManager::Read(json, "default", defaultData)) {
        return false;
    }

    jsonData_.defaultData = defaultData;
    // 最初はdefaultを使用する
    jsonData_.currentData = defaultData;

    // currentが正常に読み込めた場合だけcurrentを優先する
    EquipmentData currentData = defaultData;
    hasCurrent_ = false;
    if (JsonManager::Read(json, "current", currentData)) {
        jsonData_.currentData = currentData;
        hasCurrent_ = true;
    }

    // 最終的なデータを反映
    data = jsonData_.currentData;
    return true;
}

// =============================================================================
// JSON保存
// =============================================================================
bool EquipmentDataJson::Save(const EquipmentData& data) {
    // 保存用のコピーを作成
    jsonData_.currentData = data;
    // JSONに保存
    if (!SaveJson()) {
        return false;
    }
    hasCurrent_ = true;
    return true;
}

// =============================================================================
// 初期値に戻す
// =============================================================================
bool EquipmentDataJson::Reset(EquipmentData& data) {
    // defaultをcurrentに反映
    jsonData_.currentData = jsonData_.defaultData;
    // データに反映
    data = jsonData_.defaultData;
    // JSONにも反映
    return SaveJson();
}

// =============================================================================
// JSONファイルに保存
// =============================================================================
bool EquipmentDataJson::SaveJson() {
    using Json = JsonManager::Json;
    Json json;
    // defaultを保存
    json["default"] = ToRoundedJson(jsonData_.defaultData);
    // currentを保存
    json["current"] = ToRoundedJson(jsonData_.currentData);
    return JsonManager::Save(kEquipmentJsonPath, json);
}

// =============================================================================
// EquipmentData全体を小数点以下3桁に丸めたJSONに変換
// =============================================================================
JsonManager::Json EquipmentDataJson::ToRoundedJson(const EquipmentData& data) {
    using Json = JsonManager::Json;
    Json json;

    // =========================================
    // シールドデータ
    // =========================================
    json["shield"]["shield"] = Round3(data.shield.shield);
    json["shield"]["maxshield"] = Round3(data.shield.maxshield);
    json["shield"]["rechargetime"] = Round3(data.shield.rechargetime);
    json["shield"]["rechargerate"] = Round3(data.shield.rechargerate);

    // =========================================
    // シールドオブジェクト設定
    // =========================================
    json["shield"]["isvisible"] = data.shield.isvisible;

    // Offset    
    json["shield"]["offset"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(data.shield.offset.x)),
        static_cast<float>(Round3(data.shield.offset.y)),
        static_cast<float>(Round3(data.shield.offset.z))
    };

    // =========================================
    // 近距離攻撃データ
    // =========================================
    const AttackData& meleeAttack = data.melee.attack;
    json["attack"]["melee"]["attack"]["damage"] = Round3(meleeAttack.damage);
    json["attack"]["melee"]["attack"]["maxdamage"] = Round3(meleeAttack.maxdamage);
    json["attack"]["melee"]["attack"]["attackinterval"] = Round3(meleeAttack.attackinterval);
    json["attack"]["melee"]["attack"]["startupframes"] = meleeAttack.startupframes;
    json["attack"]["melee"]["attack"]["activeframes"] = meleeAttack.activeframes;
    json["attack"]["melee"]["attack"]["recoveryframes"] = meleeAttack.recoveryframes;

    const auto& meleeTransform = data.melee.transform;

    json["attack"]["melee"]["transform"]["translate"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(meleeTransform.translate.x)),
        static_cast<float>(Round3(meleeTransform.translate.y)),
        static_cast<float>(Round3(meleeTransform.translate.z))
    };

    json["attack"]["melee"]["transform"]["rotate"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(meleeTransform.rotate.x)),
        static_cast<float>(Round3(meleeTransform.rotate.y)),
        static_cast<float>(Round3(meleeTransform.rotate.z))
    };

    json["attack"]["melee"]["transform"]["scale"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(meleeTransform.scale.x)),
        static_cast<float>(Round3(meleeTransform.scale.y)),
        static_cast<float>(Round3(meleeTransform.scale.z))
    };

    // =========================================
    // 遠距離攻撃データ
    // =========================================
    const AttackData& rangedAttack = data.ranged.attack;

    json["attack"]["ranged"]["attack"]["damage"] = Round3(rangedAttack.damage);
    json["attack"]["ranged"]["attack"]["maxdamage"] = Round3(rangedAttack.maxdamage);
    json["attack"]["ranged"]["attack"]["attackinterval"] = Round3(rangedAttack.attackinterval);
    json["attack"]["ranged"]["attack"]["startupframes"] = rangedAttack.startupframes;
    json["attack"]["ranged"]["attack"]["activeframes"] = rangedAttack.activeframes;
    json["attack"]["ranged"]["attack"]["recoveryframes"] = rangedAttack.recoveryframes;

    // Transform
    const auto& rangedTransform = data.ranged.transform;

    json["attack"]["ranged"]["transform"]["translate"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(rangedTransform.translate.x)),
        static_cast<float>(Round3(rangedTransform.translate.y)),
        static_cast<float>(Round3(rangedTransform.translate.z))
    };

    json["attack"]["ranged"]["transform"]["rotate"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(rangedTransform.rotate.x)),
        static_cast<float>(Round3(rangedTransform.rotate.y)),
        static_cast<float>(Round3(rangedTransform.rotate.z))
    };

    json["attack"]["ranged"]["transform"]["scale"] = TuboEngine::Math::Vector3{
        static_cast<float>(Round3(rangedTransform.scale.x)),
        static_cast<float>(Round3(rangedTransform.scale.y)),
        static_cast<float>(Round3(rangedTransform.scale.z))
    };

    return json;
}