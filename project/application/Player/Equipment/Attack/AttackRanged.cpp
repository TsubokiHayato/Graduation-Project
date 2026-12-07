#include "AttackRanged.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "Input.h"
#include "LineManager.h"

using namespace TuboEngine;

// =============================================================================
// 初期化
// =============================================================================
void AttackRanged::Initialize(const RangedAttackData& data, TuboEngine::Camera* camera) {
    // データを受け取る
    data_ = data;
    // オブジェクトの生成、初期化
    object_ = std::make_unique<Object3d>();
    object_->Initialize("block/block.obj");
    object_->SetCamera(camera);

    // 攻撃状態を初期化
    data_.attack.state = AttackState::None;
    // 初期値設定
    effectivemaxdamage_ = 0.0f;
    isediting_ = false;

    // 攻撃中のビーム(仮)オブジェクトオフセット
    chargeOffset_ = { 0.0f, 0.0f, 0.0f };
    // ビームの初期位置
    beamPosition_ = object_->GetPosition();
    // ビーム発射状態
    isBeamActive_ = false;
    // ビーム初期化
    beamStart_ = {};
    beamEnd_ = {};
    wasRPressed_ = false;
}

// =============================================================================
// 更新処理
// =============================================================================
void AttackRanged::Update(const TuboEngine::Transform& transform) {
    Input* input = Input::GetInstance();
    // Rキーの状態
    bool isRPressed = input->PushKey(DIK_R);
    // クールタイム中なら終了
    if (UpdateCooldown(isRPressed)) {
        return;
    }

    // ビーム描画中なら終了
    if (UpdateBeam(isRPressed)) {
        return;
    }

    // プレイヤーに合わせて遠距離攻撃オブジェクトを更新
    UpdatePosition(transform);
    object_->SetRotation(data_.transform.rotate);
    object_->SetScale(data_.transform.scale);
    object_->Update();

    // チャージ処理
    UpdateCharge(isRPressed);
}

// =============================================================================
// 描画処理
// =============================================================================
void AttackRanged::Draw() {
    // 発射位置のオブジェクト(非表示にする)
   // object_->Draw();

    // ビーム描画中
    if (beamFrames_ > 0) {
        LineManager* lineManager = LineManager::GetInstance();
        lineManager->DrawLine(beamStart_, beamEnd_, { 0.0f, 1.0f, 1.0f, 1.0f });
    }
}

// =============================================================================
// 設定反映
// =============================================================================
void AttackRanged::ApplySettings(const RangedAttackData& data) {
    data_ = data;
    // 攻撃状態を初期化
    data_.attack.state = AttackState::None;
}

// =============================================================================
// エネルギー出力率設定
// =============================================================================
void AttackRanged::SetOutputRate(float outputRate) {
    // 出力率を0.0～1.0に制限
    outputRate = std::clamp(outputRate, 0.0f, 1.0f);
    // 基準最大攻撃力から実際の最大攻撃力を計算
    effectivemaxdamage_ = data_.attack.maxdamage * outputRate;
    // 現在の攻撃力を最大値以内に収める
    data_.attack.damage = std::min(data_.attack.damage, effectivemaxdamage_);
}

// =============================================================================
// オブジェクトの位置更新
// =============================================================================
void AttackRanged::UpdatePosition(const TuboEngine::Transform& transform) {

    Input* input = Input::GetInstance();

    // Rキーを押している間
    if (input->PushKey(DIK_R)) {

        isBeamActive_ = false;

        // プレイヤー位置を基準に配置
        TuboEngine::Math::Vector3 position{
            transform.translate.x + chargeOffset_.x,
            transform.translate.y + chargeOffset_.y,
            transform.translate.z + chargeOffset_.z
        };

        object_->SetPosition(position);
    } else {

        // ビームがまだ発射されていない場合
        if (!isBeamActive_) {

            // オブジェクトの位置を始点にする
            beamStart_ = object_->GetPosition();

            // Z方向前方へビームを伸ばす
            beamEnd_ = {
                beamStart_.x,
                beamStart_.y,
                beamStart_.z + beamLength_
            };

            isBeamActive_ = true;
        }
    }
}

// =============================================================================
// 2つのオブジェクト間の方向ベクトルを計算
// =============================================================================
TuboEngine::Math::Vector3 AttackRanged::CalculateDirection(const TuboEngine::Math::Vector3& start, const TuboEngine::Math::Vector3& target) {
    // 2点間の差を計算
    TuboEngine::Math::Vector3 direction{
        target.x - start.x,
        target.y - start.y,
        target.z - start.z
    };

    // ベクトルの長さを計算
    float length = std::sqrt(
        direction.x * direction.x +
        direction.y * direction.y +
        direction.z * direction.z
    );

    // 正規化（長さを1にする）
    if (length > 0.0001f) {
        direction.x /= length;
        direction.y /= length;
        direction.z /= length;
    }
    return direction;
}

bool AttackRanged::UpdateCooldown(bool isRPressed) {
    if (cooldownFrames_ <= 0) {
        return false;
    }
    cooldownFrames_--;
    wasRPressed_ = isRPressed;
    return true;
}

bool AttackRanged::UpdateBeam(bool isRPressed) {

    if (beamFrames_ <= 0) {
        return false;
    }
    beamFrames_--;
    if (beamFrames_ <= 0) {
        // ビーム終了後、クールタイム開始
        cooldownFrames_ = data_.attack.recoveryframes;
    }
    wasRPressed_ = isRPressed;
    return true;
}

void AttackRanged::UpdateCharge(bool isRPressed) {
    // Rキーを押している間
    if (isRPressed) {
        isCharging_ = true;
        // チャージ時間を加算
        if (chargeFrames_ < data_.attack.startupframes) {
            chargeFrames_++;
        }
    }
    // Rキーを離した瞬間
    if (wasRPressed_ && !isRPressed && isCharging_) {
        // 必要なチャージ時間を満たしているか
        if (chargeFrames_ >= data_.attack.startupframes) {
            FireBeam();
        }
        // チャージ状態をリセット
        isCharging_ = false;
        chargeFrames_ = 0;
    }
    wasRPressed_ = isRPressed;
}

void AttackRanged::FireBeam() {
    // ビームの始点
    beamStart_ = object_->GetPosition();
    // 仮にZ方向へ発射
    beamEnd_ = { beamStart_.x, beamStart_.y, beamStart_.z + beamLength_ };
    // ビーム描画時間を設定
    beamFrames_ = data_.attack.activeframes;
}

// =============================================================================
// ビームの長さを設定
// =============================================================================
void AttackRanged::SetBeamLength(float length) {
    beamLength_ = (std::max)(0.0f, length);
}

// =============================================================================
// ImGui
// =============================================================================
void AttackRanged::DrawImGui() {
#ifdef USE_IMGUI

    if (ImGui::CollapsingHeader("遠距離攻撃", ImGuiTreeNodeFlags_DefaultOpen)) {

        // 攻撃力ゲージ
        ImGui::Text("攻撃力 : %.1f / %.1f", data_.attack.damage, data_.attack.maxdamage);

        float damageRate = 0.0f;

        if (data_.attack.maxdamage > 0.0f) {
            damageRate = data_.attack.damage / data_.attack.maxdamage;
        }

        // 攻撃ゲージ（黄色）        
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.75f, 0.2f, 1.0f));
        ImGui::ProgressBar(damageRate, ImVec2(-1.0f, 0.0f));
        ImGui::PopStyleColor();

        // 攻撃状態を表示
        const char* stateName = "待機";

        switch (data_.attack.state) {
        case AttackState::None:
            stateName = "待機";
            break;
        case AttackState::Startup:
            stateName = "発生前";
            break;
        case AttackState::Active:
            stateName = "攻撃中";
            break;
        case AttackState::Recovery:
            stateName = "硬直中";
            break;
        }

        ImGui::Text("攻撃状態 : %s", stateName);

        ImGui::Separator();

        // =========================================
        // チャージ状態
        // =========================================
        ImGui::SeparatorText("チャージ状態");
        float chargeRate = 0.0f;
        if (data_.attack.startupframes > 0) {
            chargeRate = static_cast<float>(chargeFrames_) / static_cast<float>(data_.attack.startupframes);
        }
        ImGui::Text("チャージ : %s", isCharging_ ? "チャージ中" : "待機中");
        ImGui::Text("チャージ時間 : %.2f / %.2f 秒", chargeFrames_ / 60.0f, data_.attack.startupframes / 60.0f);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.2f, 0.7f, 1.0f, 1.0f));
        ImGui::ProgressBar(chargeRate, ImVec2(-1.0f, 0.0f), "チャージ");
        ImGui::PopStyleColor();
        // =========================================
        // クールタイム状態
        // =========================================
        ImGui::SeparatorText("クールタイム");
        float cooldownRate = 0.0f;

        if (data_.attack.recoveryframes > 0) {
            cooldownRate = static_cast<float>(cooldownFrames_) / static_cast<float>(data_.attack.recoveryframes);
        }

        ImGui::Text("クールタイム : %s", cooldownFrames_ > 0 ? "クールタイム中" : "攻撃可能");
        ImGui::Text("残り時間 : %.2f 秒", cooldownFrames_ / 60.0f);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.4f, 0.3f, 1.0f));
        ImGui::ProgressBar(cooldownRate, ImVec2(-1.0f, 0.0f), "クールタイム");
        ImGui::PopStyleColor();
        // =========================================
        // ビーム状態
        // =========================================
        ImGui::SeparatorText("ビーム状態");
        float beamRate = 0.0f;
        if (data_.attack.activeframes > 0) {
            beamRate = static_cast<float>(beamFrames_) / static_cast<float>(data_.attack.activeframes);
        }
        ImGui::Text("ビーム : %s", beamFrames_ > 0 ? "攻撃中" : "未発射");
        ImGui::Text("攻撃残り時間 : %.2f / %.2f 秒", beamFrames_ / 60.0f, data_.attack.activeframes / 60.0f);
        // 攻撃中ゲージ（緑色）
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.2f, 0.85f, 0.4f, 1.0f));
        ImGui::ProgressBar(beamRate, ImVec2(-1.0f, 0.0f), "攻撃中");
        ImGui::PopStyleColor();

        // 設定変更前の値を保存
        float oldMaxDamage = data_.attack.maxdamage;
        float oldAttackInterval = data_.attack.attackinterval;

        int oldStartupFrames = data_.attack.startupframes;
        int oldActiveFrames = data_.attack.activeframes;
        int oldRecoveryFrames = data_.attack.recoveryframes;

        // Transformの変更前の値を保存
        auto oldTransform = data_.transform;

        // 攻撃中は設定変更不可
        bool isAttacking = isCharging_ || beamFrames_ > 0 || cooldownFrames_ > 0;
        ImGui::BeginDisabled(isAttacking);

        // 攻撃設定
        ImGui::DragFloat("最大攻撃力", &data_.attack.maxdamage, 1.0f, 0.0f);
        ImGui::DragFloat("攻撃間隔", &data_.attack.attackinterval, 0.1f, 0.0f);

        ImGui::DragInt("発生までのフレーム数", &data_.attack.startupframes, 1.0f, 0);
        ImGui::DragInt("攻撃持続フレーム数", &data_.attack.activeframes, 1.0f, 0);
        ImGui::DragInt("攻撃後の硬直フレーム数", &data_.attack.recoveryframes, 1.0f, 0);

        ImGui::SeparatorText("オブジェクト設定");

        // オブジェクト設定
        ImGui::DragFloat3("位置 (遠)", &data_.transform.translate.x, 0.01f);
        ImGui::DragFloat3("回転 (遠)", &data_.transform.rotate.x, 0.01f);
        ImGui::DragFloat3("スケール (遠)", &data_.transform.scale.x, 0.01f);

        ImGui::EndDisabled();

        // 設定値が変更されたか判定
        isediting_ =
            oldMaxDamage != data_.attack.maxdamage ||
            oldAttackInterval != data_.attack.attackinterval ||
            oldStartupFrames != data_.attack.startupframes ||
            oldActiveFrames != data_.attack.activeframes ||
            oldRecoveryFrames != data_.attack.recoveryframes ||
            // 位置
            oldTransform.translate.x != data_.transform.translate.x ||
            oldTransform.translate.y != data_.transform.translate.y ||
            oldTransform.translate.z != data_.transform.translate.z ||
            // 回転
            oldTransform.rotate.x != data_.transform.rotate.x ||
            oldTransform.rotate.y != data_.transform.rotate.y ||
            oldTransform.rotate.z != data_.transform.rotate.z ||
            // スケール
            oldTransform.scale.x != data_.transform.scale.x ||
            oldTransform.scale.y != data_.transform.scale.y ||
            oldTransform.scale.z != data_.transform.scale.z;

        // 現在の攻撃力を更新
        data_.attack.damage = effectivemaxdamage_;
    }

#endif
}