#include "AttackMelee.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "Input.h"

using namespace TuboEngine;

// =============================================================================
// 初期化
// =============================================================================
void AttackMelee::Initialize(const MeleeAttackData& data, TuboEngine::Camera* camera) {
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

    // 攻撃開始位置
    startOffset_ = { 0.0f, 4.0f, 2.0f };
    // 攻撃終了位置
    endOffset_ = { 0.0f, 0.0f, 2.0f };
    // キーを押しているか
    isAttacking_ = false;
    // 当たり判定が有効か
    isHitActive_ = false;
    // 攻撃アニメーションの経過フレーム
    attackFrames_ = 0;
    // 攻撃アニメーションの時間
    maxAttackFrames_ = 10;
    // 振り下ろす角度
    startAngle_ = -1.0f;
    endAngle_ = 1.0f;
    // 現在の攻撃オフセット
    currentOffset_ = { 0.0f, 0.0f, 0.0f };
    // 現在の攻撃角度
    currentAngle_ = 0.0f;
    // クールタイムの残りフレーム
    cooldownFrames_ = 0;
}

// =============================================================================
// 更新処理
// =============================================================================
void AttackMelee::Update(const TuboEngine::Transform& transform) {
    Input* input = Input::GetInstance();

     // クールタイム更新
    bool isCooldown = UpdateCooldown();

    // クールタイム中でなければ攻撃開始
    if (!isCooldown && input->TriggerKey(DIK_F) && !isAttacking_) {
        StartAttack();
    }

    // 攻撃アニメーション更新
    bool useAttackPose = UpdateAttack();

    // オブジェクト位置更新
    UpdatePosition(transform, useAttackPose);
}

// =============================================================================
// 描画処理
// =============================================================================
void AttackMelee::Draw() {
	// 攻撃アニメーション中のみ描画
    if (isHitActive_) {
        object_->Draw();
    }
}

// =============================================================================
// 設定反映
// =============================================================================
void AttackMelee::ApplySettings(const MeleeAttackData& data) {
    data_ = data;
    // 攻撃状態を初期化
    data_.attack.state = AttackState::None;
}

// =============================================================================
// エネルギー出力率設定
// =============================================================================
void AttackMelee::SetOutputRate(float outputRate) {
    // 出力率を0.0～1.0に制限
    outputRate = std::clamp(outputRate, 0.0f, 1.0f);    
    // 基準最大攻撃力から実際の最大攻撃力を計算
    effectivemaxdamage_ = data_.attack.maxdamage * outputRate;
    // 現在の攻撃力を最大値以内に収める
    data_.attack.damage = std::min(data_.attack.damage, effectivemaxdamage_);
}

// =============================================================================
// 攻撃開始
// =============================================================================
void AttackMelee::StartAttack() {
    isAttacking_ = true;
    isHitActive_ = false;
    attackFrames_ = 0;
    currentOffset_ = startOffset_;
    currentAngle_ = startAngle_;
}

// =============================================================================
// 攻撃更新
// =============================================================================
bool AttackMelee::UpdateAttack() {
    // 攻撃していなければ終了
    if (!isAttacking_) {
        isHitActive_ = false;
        return false;
    }
    // 経過フレームを加算
    attackFrames_++;
    // 進行度を0.0～1.0に変換
    float t = static_cast<float>(attackFrames_) / maxAttackFrames_;
    t = (std::min)(t, 1.0f);
    // 位置を補間
    currentOffset_ = {
        startOffset_.x + (endOffset_.x - startOffset_.x) * t,
        startOffset_.y + (endOffset_.y - startOffset_.y) * t,
        startOffset_.z + (endOffset_.z - startOffset_.z) * t
    };
    // 回転を補間
    currentAngle_ = startAngle_ + (endAngle_ - startAngle_) * t;
    // 攻撃アニメーション中は当たり判定を有効にする
    isHitActive_ = true;
    // 攻撃終了
    if (attackFrames_ >= maxAttackFrames_) {
        isAttacking_ = false;
        isHitActive_ = false;
        attackFrames_ = 0;
        // クールタイム開始
        cooldownFrames_ = (std::max)(0, data_.attack.recoveryframes);
    }
    // 今フレームに攻撃モーションを更新したか
    return true;
}

// =============================================================================
// オブジェクト位置更新
// =============================================================================
void AttackMelee::UpdatePosition(const TuboEngine::Transform& transform, bool useAttackPose) {
    TuboEngine::Math::Vector3 position{};
    if (useAttackPose) {
        // プレイヤー位置 + 攻撃オフセット
        position = {
            transform.translate.x + currentOffset_.x,
            transform.translate.y + currentOffset_.y,
            transform.translate.z + currentOffset_.z
        };
        // 攻撃中の回転
        object_->SetRotation({ currentAngle_, data_.transform.rotate.y, data_.transform.rotate.z });
    } else {
        // 通常の追従位置
        position = {
            transform.translate.x + data_.transform.translate.x,
            transform.translate.y + data_.transform.translate.y,
            transform.translate.z + data_.transform.translate.z
        };

        // 通常の回転
        object_->SetRotation(data_.transform.rotate);
    }
    object_->SetPosition(position);
    object_->SetScale(data_.transform.scale);
    object_->Update();
}

// =============================================================================
// クールタイム更新
// =============================================================================
bool AttackMelee::UpdateCooldown() {
    // クールタイムがなければ終了
    if (cooldownFrames_ <= 0) {
        return false;
    }
    // 残りフレームを減らす
    cooldownFrames_--;
    return true;
}

// =============================================================================
// ImGui
// =============================================================================
void AttackMelee::DrawImGui() {
#ifdef USE_IMGUI

    if (ImGui::CollapsingHeader("近距離攻撃", ImGuiTreeNodeFlags_DefaultOpen)) {

        // 攻撃力ゲージ
        ImGui::Text("攻撃力（近） : %.1f / %.1f", data_.attack.damage, data_.attack.maxdamage);

        float damageRate = 0.0f;

        // 最大ダメージが0より大きい場合のみ割合を計算
        if (data_.attack.maxdamage > 0.0f) {
            damageRate = data_.attack.damage / data_.attack.maxdamage;
        }

        // 攻撃ゲージ（赤色）
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.25f, 0.25f, 1.0f));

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

        ImGui::Text("攻撃状態（近） : %s", stateName);

        ImGui::Separator();

        // 攻撃アニメーション進行度
        float attackRate = 0.0f;
        if (maxAttackFrames_ > 0) {
            attackRate = static_cast<float>(attackFrames_) / maxAttackFrames_;
        }
        attackRate = (std::min)(attackRate, 1.0f);

        ImGui::Text("攻撃モーション : %d / %d", attackFrames_, maxAttackFrames_);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(1.0f, 0.5f, 0.2f, 1.0f));
        ImGui::ProgressBar(attackRate, ImVec2(-1.0f, 0.0f));
        ImGui::PopStyleColor();

        // クールタイム進行度
        float cooldownRate = 0.0f;
        if (data_.attack.recoveryframes > 0) {
            cooldownRate = static_cast<float>(data_.attack.recoveryframes - cooldownFrames_) / data_.attack.recoveryframes;
        }
        cooldownRate = (std::min)(cooldownRate, 1.0f);
        ImGui::Text("クールタイム : %d / %d", data_.attack.recoveryframes - cooldownFrames_, data_.attack.recoveryframes);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.3f, 0.6f, 1.0f, 1.0f));
        ImGui::ProgressBar(cooldownRate, ImVec2(-1.0f, 0.0f));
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
        bool isAttacking = data_.attack.state != AttackState::None || isAttacking_;
        ImGui::BeginDisabled(isAttacking);

        // 攻撃設定
        ImGui::DragFloat("最大攻撃力（近）", &data_.attack.maxdamage, 1.0f, 0.0f);
        ImGui::DragFloat("攻撃間隔（近）", &data_.attack.attackinterval, 0.1f, 0.0f);

        ImGui::DragInt("発生までのフレーム数（近）", &data_.attack.startupframes, 1.0f, 0);
        ImGui::DragInt("攻撃持続フレーム数（近）", &data_.attack.activeframes, 1.0f, 0);
        ImGui::DragInt("攻撃後の硬直フレーム数（近）", &data_.attack.recoveryframes, 1.0f, 0);

        ImGui::SeparatorText("オブジェクト設定");

        // オブジェクト設定
        ImGui::DragFloat3("位置（近）", &data_.transform.translate.x, 0.01f);
        ImGui::DragFloat3("回転（近）", &data_.transform.rotate.x, 0.01f);
        ImGui::DragFloat3("スケール（近）", &data_.transform.scale.x, 0.01f);

        ImGui::SeparatorText("攻撃モーション設定(ここは保存未対応なのでコード側で管理)");

        // 攻撃モーションの時間
        ImGui::DragInt("振り下ろし時間", &maxAttackFrames_, 1.0f, 1);
        // 攻撃開始位置
        ImGui::DragFloat3("攻撃開始位置", &startOffset_.x, 0.01f);
        // 攻撃終了位置
        ImGui::DragFloat3("攻撃終了位置", &endOffset_.x, 0.01f);
        // 攻撃開始角度
        ImGui::DragFloat("開始角度", &startAngle_, 0.01f);
        // 攻撃終了角度
        ImGui::DragFloat("終了角度", &endAngle_, 0.01f);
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