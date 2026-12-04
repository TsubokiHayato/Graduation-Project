#include "AttackRanged.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "Input.h"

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

    // 攻撃中のオフセット
    chargeOffset_ = { 0.0f, 3.0f, 0.0f };

    // 当たり判定の生成
    collider_ = std::make_unique<AttackRangedCollider>();
    // 当たり判定の初期化
    collider_->Initialize();
    // 当たり判定の半径
    collider_->SetRadius(1.5f);
    // 初期位置をオブジェクトに合わせる
    collider_->SetCenterPosition(object_->GetPosition());
}

// =============================================================================
// 更新処理
// =============================================================================
void AttackRanged::Update(const TuboEngine::Transform& transform) {

    UpdatePosition(transform);

	object_->SetRotation(data_.transform.rotate);
	object_->SetScale(data_.transform.scale);
    object_->Update();
}


// =============================================================================
// 描画処理
// =============================================================================
void AttackRanged::Draw() {
    object_->Draw();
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

    TuboEngine::Math::Vector3 offset{};

    // Rキーを押している間
    if (input->PushKey(DIK_R)) {
        offset = chargeOffset_;
    }
    // 通常時
    else {
        offset = data_.transform.translate;
    }

    // プレイヤー位置を基準に配置
    TuboEngine::Math::Vector3 position{
        transform.translate.x + offset.x,
        transform.translate.y + offset.y,
        transform.translate.z + offset.z
    };

    object_->SetPosition(position);

    // 当たり判定の位置を更新
  /*  if (collider_) {
        collider_->SetCenterPosition(object_->GetPosition());
        collider_->Draw();
    }*/

    // 当たり判定の位置とサイズを更新
    if (collider_) {
        collider_->SetCenterPosition(object_->GetPosition());
        // Z方向のスケール比を計算
        float scaleRatio = data_.transform.scale.z;
        // Rキーを押している間
        if (input->PushKey(DIK_R)) {
            scaleRatio += 3.0f;
        }
        // 基準半径にスケール比を適用
        collider_->SetRadius(1.5f * scaleRatio);
        // 当たり判定を描画
        collider_->Draw();
    }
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

        // 設定変更前の値を保存
        float oldMaxDamage = data_.attack.maxdamage;
        float oldAttackInterval = data_.attack.attackinterval;

        int oldStartupFrames = data_.attack.startupframes;
        int oldActiveFrames = data_.attack.activeframes;
        int oldRecoveryFrames = data_.attack.recoveryframes;

        // Transformの変更前の値を保存
        auto oldTransform = data_.transform;

        // 攻撃中は設定変更不可
        bool isAttacking = data_.attack.state != AttackState::None;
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