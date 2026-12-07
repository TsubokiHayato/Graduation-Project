#include "EquipmentManager.h"
#include "../MeleeFeature.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// シングルトン用インスタンス
EquipmentManager* EquipmentManager::instance_ = nullptr;

// =========================================
// シングルトンインスタンスの取得
// =========================================
EquipmentManager* EquipmentManager::GetInstance() {
    // まだインスタンスが生成されていなければ作成
    if (instance_ == nullptr) {
        instance_ = new EquipmentManager;
    }
    return instance_;
}

// =========================================
// 終了処理
// =========================================
void EquipmentManager::Finalize() {
    // インスタンスを削除してnullptrに戻す
    delete instance_;
    instance_ = nullptr;
}

// =========================================
// Initialize
// =========================================
void EquipmentManager::Initialize(TuboEngine::Camera* camera) {
    // カメラを保持
    camera_ = camera;
    // 装備データを読み込む
    dataJson_ = std::make_unique<EquipmentDataJson>();
    dataJson_->Load(data_);
    // シールド初期化
    shield_.Initialize(data_.shield, camera);
    // 近距離攻撃初期化
    attackmelee_.Initialize(data_.melee, camera);
    // 遠距離攻撃初期化
    attackranged_.Initialize(data_.ranged, camera);
}

// =========================================
// Update
// =========================================
void EquipmentManager::Update(const PlayerEnergyData& energyData, const TuboEngine::Transform& transform) {
    // シールド出力率を反映
    shield_.SetOutputRate(energyData.shield / 100.0f);
    // 近距離攻撃出力率を反映
    attackmelee_.SetOutputRate(energyData.fight / 100.0f);
    // 遠距離攻撃出力率を反映
    attackranged_.SetOutputRate(energyData.beam / 100.0f);

    // シールド更新
    shield_.Update(transform.translate);
    // 近距離攻撃更新（止めている間はしない。MeleeFeature.h）
    if (kMeleeEnabled) {
        attackmelee_.Update(transform.translate);
    }
    // 遠距離攻撃更新
    attackranged_.Update(transform);
}

// =========================================
// Draw
// =========================================
void EquipmentManager::Draw() {
    // シールド 描画
    shield_.Draw();
    // 近距離攻撃 描画（止めている間は出さない。MeleeFeature.h）
    if (kMeleeEnabled) {
        attackmelee_.Draw();
    }
    // 遠距離攻撃 描画
    attackranged_.Draw();
}

// =========================================
// 攻撃のエフェクト（遠距離ビームの光の帯）
// =========================================
void EquipmentManager::DrawEffects() {
    attackranged_.DrawEffects();
}

// =========================================
// ダメージ処理
// =========================================
void EquipmentManager::TakeDamage(float damage, PlayerHP& hp, PlayerState& state) {
    // シールドでダメージを吸収
    float remainingDamage = shield_.TakeDamage(damage);
    // シールドで吸収しきれなかった場合、HPへダメージを渡す
    if (remainingDamage > 0.0f) {
        hp.TakeDamage(remainingDamage, state);
    }
}


// =========================================
// JSONにデータを保存
// =========================================
void EquipmentManager::DataSave(const std::string& type) {
    // シールドのみ保存
    if (type == "Shield") {
        // 現在のシールドデータを取得
        data_.shield = shield_.GetShieldData();
        // 保存時は現在のシールドを満タン状態にする
        data_.shield.shield = data_.shield.maxshield;
    }    
    // 近距離攻撃のみ保存
    else if (type == "Melee") {
        // 現在の近距離攻撃データを取得
        data_.melee = attackmelee_.GetMeleeAttackData();
        // 保存時は現在の近距離攻撃を満タン状態にする
        data_.melee.attack.damage = data_.melee.attack.maxdamage;        
    }  
    // 遠距離攻撃のみ保存
    else if (type == "Ranged") {
        // 現在の近距離攻撃データを取得
        data_.ranged = attackranged_.GetRangedAttackData();
        // 保存時は現在の近距離攻撃を満タン状態にする
        data_.ranged.attack.damage = data_.ranged.attack.maxdamage;
    }
    // JSON保存
    dataJson_->Save(data_);
}

// =========================================
// 初期値に戻す
// =========================================
void EquipmentManager::DataReset(const std::string& type) {
    if (dataJson_->Reset(data_)) {
        // シールドのみリセット
        if (type == "Shield") {
            // 読み込んだ設定値をシールドに反映し、再初期化        
            shield_.ApplySettings(data_.shield);
        }
        // 近距離攻撃のみリセット
        else if (type == "Melee") {
            // 読み込んだ設定値を近距離攻撃に反映し、再初期化
            attackmelee_.ApplySettings(data_.melee);
        }
        // 近距離攻撃のみリセット
        else if (type == "Ranged") {
            // 読み込んだ設定値を近距離攻撃に反映し、再初期化
            attackranged_.ApplySettings(data_.ranged);
        }        
    }
}


// =========================================
// ImGui
// =========================================
void EquipmentManager::DrawImGui(PlayerHP& hp, PlayerState& state) {
#ifdef USE_IMGUI
    // 各装備の設定
    ImGui::Begin("Equipment");
    // 設定編集中、またはデータ未初期化の場合はSave・Resetを禁止
    bool disabled = shield_.IsEditing() || attackmelee_.IsEditing() || attackranged_.IsEditing() || dataJson_ == nullptr;

    // =========================================
    // シールド設定   
    // ========================================= 
    shield_.DrawImGui();
    // シールドのダメージ確認用
    if (ImGui::Button("ダメ-ジテスト (50)")) {
        TakeDamage(50.0f, hp, state);
    }
    ImGui::BeginDisabled(disabled);
    // セーブ関数
    if (ImGui::Button("保存（シールド）")) {
        DataSave("Shield");
    }
    // リセット関数
    if (ImGui::Button("初期化（シールド）")) {
        DataReset("Shield");
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    // =========================================
    // シールド設定完了
    // =========================================

    // =========================================
    // 近距離攻撃設定
    // =========================================
    if (kMeleeEnabled) {
        attackmelee_.DrawImGui();

        ImGui::BeginDisabled(disabled);
        // セーブ関数
        if (ImGui::Button("保存（近）")) {
            DataSave("Melee");
        }
        // リセット関数
        if (ImGui::Button("初期化（近）")) {
            DataReset("Melee");
        }
        ImGui::EndDisabled();
    } else {
        ImGui::TextDisabled("近距離攻撃：停止中（MeleeFeature.h の kMeleeEnabled）");
    }
    ImGui::Separator();
    // =========================================
    // 近距離攻撃設定完了
    // =========================================

    // =========================================
    // 遠距離攻撃設定
    // =========================================
    attackranged_.DrawImGui();

    ImGui::BeginDisabled(disabled);
    // セーブ関数
    if (ImGui::Button("保存（遠）")) {
        DataSave("Ranged");
    }
    // リセット関数
    if (ImGui::Button("初期化（遠）")) {
        DataReset("Ranged");
    }
    ImGui::EndDisabled();
    ImGui::Separator();
    // =========================================
    // 遠距離攻撃設定完了
    // =========================================

    ImGui::End();
#endif
}