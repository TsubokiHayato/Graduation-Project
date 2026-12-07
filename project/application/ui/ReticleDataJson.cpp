#include "ReticleDataJson.h"

using namespace TuboEngine;

// =============================================================================
// JSON読み込み
// =============================================================================
bool ReticleDataJson::Load(ReticleData& data) {
    // ファイルが無いときに備えて、渡された値（コードの既定値）を default にしておく
    jsonData_.defaultData = data;
    jsonData_.currentData = data;
    hasCurrent_ = false;

    JsonManager::Json json;
    // ファイルを読み込む（無ければ既定値のまま。Save で作られる）
    if (!JsonManager::Load(kReticleJsonPath, json, false)) {
        return false;
    }

    // まずdefaultを読み込む（無い項目はコードの既定値のまま）
    ReticleData defaultData = data;
    JsonManager::Read(json, "default", defaultData);

    jsonData_.defaultData = defaultData;
    // 最初はdefaultを使用する
    jsonData_.currentData = defaultData;

    // currentが正常に読み込めた場合だけcurrentを優先する
    ReticleData currentData = defaultData;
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
bool ReticleDataJson::Save(const ReticleData& data) {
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
bool ReticleDataJson::Reset(ReticleData& data) {
    // defaultをcurrentに反映
    jsonData_.currentData = jsonData_.defaultData;
    // データに反映
    data = jsonData_.defaultData;
    // JSONにも反映
    if (!SaveJson()) {
        return false;
    }
    hasCurrent_ = true;
    return true;
}

// =============================================================================
// JSONファイルに保存
// =============================================================================
bool ReticleDataJson::SaveJson() {
    using Json = JsonManager::Json;
    Json json;
    // defaultを保存
    json["default"] = ToRoundedJson(jsonData_.defaultData);
    // currentを保存
    json["current"] = ToRoundedJson(jsonData_.currentData);
    return JsonManager::Save(kReticleJsonPath, json);
}

// =============================================================================
// ReticleData全体を小数点以下3桁に丸めたJSONに変換
// =============================================================================
JsonManager::Json ReticleDataJson::ToRoundedJson(const ReticleData& data) {
    using Json = JsonManager::Json;
    using TuboEngine::Math::Vector2;
    using TuboEngine::Math::Vector4;
    Json json;

    auto round2 = [](const Vector2& v) { return Vector2{Round3f(v.x), Round3f(v.y)}; };
    auto round4 = [](const Vector4& v) { return Vector4{Round3f(v.x), Round3f(v.y), Round3f(v.z), Round3f(v.w)}; };

    // =========================================
    // 形
    // =========================================
    json["center"] = round2(data.center);
    json["innerradius"] = Round3(data.innerradius);
    json["innerthickness"] = Round3(data.innerthickness);
    json["crosssize"] = Round3(data.crosssize);
    json["crossthickness"] = Round3(data.crossthickness);
    json["gaugeradius"] = Round3(data.gaugeradius);
    json["gaugethickness"] = Round3(data.gaugethickness);
    json["gap"] = Round3(data.gap);
    json["arrowsize"] = Round3(data.arrowsize);
    json["segment"] = Round3(data.segment);
    json["followspeed"] = Round3(data.followspeed);
    json["outlinewidth"] = Round3(data.outlinewidth);

    // =========================================
    // 色
    // =========================================
    json["basecolor"] = round4(data.basecolor);
    json["trackcolor"] = round4(data.trackcolor);
    json["outlinecolor"] = round4(data.outlinecolor);
    json["meleecolor"] = round4(data.meleecolor);
    json["rangedcolor"] = round4(data.rangedcolor);
    json["shieldcolor"] = round4(data.shieldcolor);
    json["boostercolor"] = round4(data.boostercolor);

    // =========================================
    // ロックオン
    // =========================================
    json["movespeed"] = Round3(data.movespeed);
    json["lockonspeed"] = Round3(data.lockonspeed);
    json["bracketradius"] = Round3(data.bracketradius);
    json["bracketlength"] = Round3(data.bracketlength);
    json["bracketthickness"] = Round3(data.bracketthickness);
    json["screenmargin"] = Round3(data.screenmargin);
    json["lockoncolor"] = round4(data.lockoncolor);

    // =========================================
    // 遠距離攻撃のゲージ
    // =========================================
    json["rangedthickness"] = Round3(data.rangedthickness);
    json["rangedreadycolor"] = round4(data.rangedreadycolor);
    json["rangedchargecolor"] = round4(data.rangedchargecolor);
    json["rangedfullcolor"] = round4(data.rangedfullcolor);
    json["rangedcooldowncolor"] = round4(data.rangedcooldowncolor);

    return json;
}
