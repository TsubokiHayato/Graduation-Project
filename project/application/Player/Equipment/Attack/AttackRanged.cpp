#include "AttackRanged.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "Input.h"
#include "LineManager.h"
#include "Boss/Fx/BossFxRenderer.h"
#include <algorithm>
#include <cmath>

using namespace TuboEngine;

AttackRanged::AttackRanged() = default;
AttackRanged::~AttackRanged() = default;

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

    // ビームの光の帯
    fx_ = std::make_unique<BossFxRenderer>();
    fx_->Initialize(camera);
    shotWidth_ = 0.0f;
    beamTime_ = 0.0f;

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
    // ビームの見た目の時間（フレームで進む攻撃に合わせて 60fps で数える）
    constexpr float kFrameTime = 1.0f / 60.0f;
    fxTime_ += kFrameTime;
    if (beamFrames_ > 0) {
        beamTime_ += kFrameTime;
    }
    // 撃つ位置：機体の砲口（SetMuzzle）、無ければプレイヤーの位置
    origin_ = hasMuzzle_ ? muzzle_ : TuboEngine::Math::Vector3{
        transform.translate.x + chargeOffset_.x,
        transform.translate.y + chargeOffset_.y,
        transform.translate.z + chargeOffset_.z
    };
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

    // ビーム描画中（光の帯は DrawEffects。光の帯が無いとき・確認用に線も出せる）
    if (beamFrames_ > 0 && (!fx_ || look_.drawLine)) {
        LineManager* lineManager = LineManager::GetInstance();
        lineManager->DrawLine(beamStart_, beamEnd_, { 0.0f, 1.0f, 1.0f, 1.0f });
    }
}

// =============================================================================
// ビームの太さの倍率（撃っている時間の中で）
//   撃った瞬間：0 → openOvershoot 倍までふくらみ、1 倍へ戻る
//   撃っている間：pulseAmount だけゆらぐ
//   最後の closeRate の割合：細くなって 0 へ
// =============================================================================
float AttackRanged::GetBeamWidthScale() const {
    const float total = static_cast<float>((std::max)(data_.attack.activeframes, 1));
    const float progress = 1.0f - static_cast<float>(beamFrames_) / total; // 0 → 1

    float scale = 1.0f;
    if (look_.openTime > 0.0f && beamTime_ < look_.openTime * 2.0f) {
        const float t = beamTime_ / look_.openTime;
        if (t < 1.0f) {
            scale = look_.openOvershoot * t;
        } else {
            scale = look_.openOvershoot + (1.0f - look_.openOvershoot) * (t - 1.0f);
        }
    }
    scale *= 1.0f + look_.pulseAmount * std::sin(fxTime_ * look_.pulseSpeed);

    if (look_.closeRate > 0.0f && progress > 1.0f - look_.closeRate) {
        const float k = std::clamp((1.0f - progress) / look_.closeRate, 0.0f, 1.0f);
        scale *= k * (2.0f - k); // 最後は細くなりながら消える
    }
    return (std::max)(scale, 0.0f);
}

// =============================================================================
// ビームの描画（光の帯）
//   外側の光 → 中間の光 → 白い芯 を重ねる。太さは撃った瞬間の遠距離の出力で決まる
//   ためている間は、砲口に今の出力の太さに合わせた光の玉がふくらむ
// =============================================================================
void AttackRanged::DrawEffects() {
    if (!fx_) {
        return;
    }
    fx_->Begin();

    if (beamFrames_ > 0) {
        const float width = shotWidth_ * GetBeamWidthScale();
        if (width > 0.001f) {
            auto withAlpha = [](TuboEngine::Math::Vector4 color, float alpha) {
                color.w *= alpha;
                return color;
            };
            const float flicker = 0.9f + 0.1f * std::sin(fxTime_ * 53.0f);
            fx_->Beam(beamStart_, beamEnd_, width * look_.glowScale, withAlpha(look_.glowColor, flicker));
            fx_->Beam(beamStart_, beamEnd_, width * look_.midScale, look_.midColor);
            fx_->Beam(beamStart_, beamEnd_, width * look_.coreScale, look_.coreColor);
            fx_->Orb(beamStart_, width * look_.muzzleScale * 0.5f, withAlpha(look_.midColor, flicker));
            fx_->Orb(beamEnd_, width * look_.endScale * 0.5f, withAlpha(look_.midColor, flicker));
        }
    } else if (isCharging_ && data_.attack.startupframes > 0) {
        // ためている：砲口の光が、今の出力での太さに合わせてふくらむ。たまりきったら脈打つ
        const float charge = std::clamp(static_cast<float>(chargeFrames_) / static_cast<float>(data_.attack.startupframes), 0.0f, 1.0f);
        const bool full = charge >= 1.0f;
        const float pulse = full ? 1.0f + 0.15f * std::sin(fxTime_ * 18.0f) : 1.0f;
        const float radius = GetWidthForOutput(outputRate_) * look_.chargeScale * charge * pulse;
        if (radius > 0.001f) {
            TuboEngine::Math::Vector4 color = look_.midColor;
            color.w *= full ? 1.0f : 0.5f + 0.5f * charge;
            fx_->Orb(origin_, radius, color);
        }
    }

    fx_->Draw();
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
    // ビームの太さ用に覚えておく
    outputRate_ = outputRate;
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

            // 撃つ位置から狙い（ボスのコア）へ
            AimBeam();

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
    // 撃っている間も、砲口と狙い（動くボスのコア）を追いかける
    AimBeam();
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
    // 撃つ位置から狙い（ボスのコア）へ
    AimBeam();
    // ビーム描画時間を設定
    beamFrames_ = data_.attack.activeframes;
    // 新しい 1 発
    hitThisShot_ = false;
    // この 1 発の太さ：撃った瞬間の遠距離の出力で決まる
    shotWidth_ = GetWidthForOutput(outputRate_);
    beamTime_ = 0.0f;
}

// =============================================================================
// 当たり判定：1 発で 1 回だけ当たる
// =============================================================================
bool AttackRanged::ConsumeHit() {
    if (beamFrames_ <= 0 || hitThisShot_) {
        return false;
    }
    hitThisShot_ = true;
    return true;
}

// =============================================================================
// ビームの始点・終点
//   始点：撃つ位置（機体の砲口、無ければプレイヤーの位置）
//   終点：狙い（SetTarget。ボスの背中のコア）。狙いが無いときは +Z 方向へ beamLength_
// =============================================================================
void AttackRanged::AimBeam() {
    beamStart_ = origin_;
    if (hasTarget_) {
        beamEnd_ = target_;
    } else {
        beamEnd_ = { beamStart_.x, beamStart_.y, beamStart_.z + beamLength_ };
    }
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

    if (ImGui::TreeNode("ビームの見た目（太さ）")) {
        ImGui::Text("今の出力 %.0f%% → 太さ %.2f m（撃っている今 %.2f m）", outputRate_ * 100.0f, GetWidthForOutput(outputRate_), GetBeamWidth());
        ImGui::DragFloat("太さ（出力 0%）", &look_.minWidth, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("太さ（出力 100%）", &look_.maxWidth, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("ふくらむ時間", &look_.openTime, 0.005f, 0.0f, 1.0f);
        ImGui::DragFloat("ふくらむ倍率", &look_.openOvershoot, 0.01f, 1.0f, 3.0f);
        ImGui::SliderFloat("細くなって消える割合", &look_.closeRate, 0.0f, 1.0f);
        ImGui::DragFloat("ゆらぎ", &look_.pulseAmount, 0.005f, 0.0f, 0.5f);
        ImGui::DragFloat("ゆらぎの速さ", &look_.pulseSpeed, 0.5f, 0.0f, 100.0f);
        ImGui::DragFloat("外側の光（倍率）", &look_.glowScale, 0.01f, 0.0f, 3.0f);
        ImGui::DragFloat("中間の光（倍率）", &look_.midScale, 0.01f, 0.0f, 3.0f);
        ImGui::DragFloat("芯（倍率）", &look_.coreScale, 0.01f, 0.0f, 3.0f);
        ImGui::ColorEdit4("外側の色", &look_.glowColor.x);
        ImGui::ColorEdit4("中間の色", &look_.midColor.x);
        ImGui::ColorEdit4("芯の色", &look_.coreColor.x);
        ImGui::DragFloat("砲口の光（倍率）", &look_.muzzleScale, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("終点の光（倍率）", &look_.endScale, 0.01f, 0.0f, 5.0f);
        ImGui::DragFloat("ためている光（倍率）", &look_.chargeScale, 0.01f, 0.0f, 5.0f);
        ImGui::Checkbox("線も出す（確認用）", &look_.drawLine);
        ImGui::TreePop();
    }

#endif
}
