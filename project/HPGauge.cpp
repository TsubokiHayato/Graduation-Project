#include "HPGauge.h"
#include "WinApp.h"
#include <algorithm>
#include "TextureManager.h"
#include <cmath>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
using namespace TuboEngine;

// 初期化
void HPGauge::Initialize(const Config& config) {
    // 初期化設定を保持
    config_ = config;

    // コード上の初期値を設定
    ResetParameters();

    // JSONが存在しない場合の初期値
    defaultJson_ = BuildJson();

    // 保存済みパラメータを読み込む
    if (!LoadData()) {

        deDataMessage_ =
            "Using default parameters.";
    }
    // 破損テクスチャの事前読み込み
    TextureManager::GetInstance()->LoadTexture(
        config_.brokenGlassTexture.c_str()
    );
    for (auto& segment : segments_) {

        // ガラス管
        segment.glass = std::make_unique<Sprite>();
        segment.glass->Initialize(config_.glassTexture);
        segment.glass->SetGetIsAdjustTextureSize(false);
        segment.glass->SetAnchorPoint({ 0.0f, 0.0f });
        segment.glass->SetSize(segmentSize_);

        // 内部のHP
        segment.hp = std::make_unique<Sprite>();
        segment.hp->Initialize(config_.hpTexture.c_str());
        // テクスチャの元サイズを保存
        segment.hpTextureSize = segment.hp->GetTextureSize();

        segment.hp->SetGetIsAdjustTextureSize(false);
        segment.hp->SetAnchorPoint({ 0.0f, 0.0f });
        segment.hp->SetSize(segmentSize_);

        // ダメージ残像
        segment.damageTrail = std::make_unique<Sprite>();

        segment.damageTrail->Initialize(
            config.damageTrailTexture.c_str()
        );

        segment.trailTextureSize =
            segment.damageTrail->GetTextureSize();

        segment.damageTrail->SetGetIsAdjustTextureSize(false);
        segment.damageTrail->SetAnchorPoint({ 0.0f, 0.0f });
        segment.damageTrail->SetSize(segmentSize_);

        // 残像の初期状態
        segment.trailFillRatio = 1.0f;
        //segment.trailStartRatio = 1.0f;
        //segment.trailTimer = 0.0f;
    }
    // ゲージ全体の残像を初期化
    previousHpRatio_ = 1.0f;
    trailHpRatio_ = 1.0f;
    trailStartHpRatio_ = 1.0f;
    trailTimer_ = 0.0f;
    // 初期状態はHP満タン
    Update(1.0f,0.0f);
}

// 更新
void HPGauge::Update(float hpRatio,float deltaTime) {

    // HP割合を0.0～1.0に制限
    hpRatio = std::clamp(hpRatio, 0.0f, 1.0f);

    // =========================
// ゲージ全体のダメージ残像
// =========================

    const bool tookGaugeDamage =
        hpRatio < previousHpRatio_;

    // ダメージを受けた場合
    if (tookGaugeDamage) {

        // 現在の残像位置から補間を開始
        trailStartHpRatio_ = (std::max)(
            trailHpRatio_,
            previousHpRatio_
            );

        trailHpRatio_ = trailStartHpRatio_;
        trailTimer_ = 0.0f;
    }
    // HP回復・リスタート
    else if (hpRatio > previousHpRatio_) {

        trailHpRatio_ = hpRatio;
        trailStartHpRatio_ = hpRatio;
        trailTimer_ = 0.0f;
    }

    // 残像の補間
    if (trailHpRatio_ > hpRatio) {

        if (!tookGaugeDamage) {
            trailTimer_ +=
                (std::max)(deltaTime, 0.0f);
        }

        if (trailTimer_ >= trailDelay_) {

            const float t = std::clamp(
                (trailTimer_ - trailDelay_) /
                (std::max)(trailDuration_, 0.0001f),
                0.0f,
                1.0f
            );

            trailHpRatio_ = std::lerp(
                trailStartHpRatio_,
                hpRatio,
                t
            );
        }
    }

    // 前フレームのHPを更新
    previousHpRatio_ = hpRatio;

    // 画面の横幅
    const float screenWidth = static_cast<float>(
        WinApp::GetInstance()->GetClientWidth()
        );

    // ゲージ全体の横幅
    const float totalWidth =
        segmentSize_.x * kSegmentCount +
        segmentSpacing_ * (kSegmentCount - 1);

    // HPゲージの配置
    float startX = 0.0f;

    switch (config_.alignment) {

    case Alignment::Left:

        startX = marginSide_;
        break;

    case Alignment::Center:

        startX = (screenWidth - totalWidth) * 0.5f;
        break;

    case Alignment::Right:

        startX = screenWidth - totalWidth - marginSide_;
        break;
    }
    // HPをセグメント数に換算
    const float remainingSegments =
        hpRatio * static_cast<float>(kSegmentCount);
    // 残像のHP
    const float trailRemainingSegments =
        trailHpRatio_ * static_cast<float>(kSegmentCount);
    for (int i = 0; i < kSegmentCount; ++i) {

        auto& segment = segments_[i];

        const bool drainFromLeft =
            config_.drainDirection ==
            DrainDirection::LeftToRight;

        // HP計算用のインデックス
        const int fillIndex = drainFromLeft
            ? kSegmentCount - 1 - i
            : i;

        // セグメントの基準座標
        segment.basePosition = {
            startX +
                i * (segmentSize_.x + segmentSpacing_),
            marginTop_
        };
        // 更新前の充填率
        const float previousFillRatio = segment.fillRatio;

        // 現在の充填率
        segment.fillRatio = std::clamp(
            remainingSegments -
            static_cast<float>(fillIndex),
            0.0f,
            1.0f
        );

        // ダメージを受けたか
        const bool tookDamage =
            segment.fillRatio < previousFillRatio;

        // 今回のダメージで破損したか
        const bool justBroken =
            previousFillRatio > 0.0f &&
            segment.fillRatio <= 0.0f;

        // HPが減少した場合
        if (tookDamage) {

            segment.effectTimer = 0.0f;
            segment.isEffectPlaying = true;
            segment.isBreakEffect = justBroken;
        }

        // HPが回復した場合
        if (segment.fillRatio > previousFillRatio) {

            segment.effectTimer = 0.0f;
            segment.isEffectPlaying = false;
            segment.isBreakEffect = false;
        }
        // =========================
        // ダメージ残像の更新
        // =========================
        // ゲージ全体の残像から
        // このセグメントの充填率を計算
        segment.trailFillRatio = std::clamp(
            trailRemainingSegments -
            static_cast<float>(fillIndex),
            0.0f,
            1.0f
        );
        // =========================
        // ガラス管の破損判定（追加）
        // =========================
        
        // 現在の充填率から破損状態を判定
        const bool shouldBreak =
            segment.fillRatio <= 0.0f;

        // 破損状態が変化したときだけ切り替える
        if (segment.isBroken != shouldBreak) {

            segment.isBroken = shouldBreak;

            if (segment.isBroken) {

                // 破損テクスチャへ切り替え
                segment.glass->SetTexture(
                    config_.brokenGlassTexture.c_str()
                );

            }
            else {

                // 正常テクスチャへ戻す
                segment.glass->SetTexture(
                    config_.glassTexture.c_str()
                );
            }

            // 切り替え先のテクスチャサイズを反映
            segment.glass->AdjustTextureSize();
        }

        // =========================
        // ガラス管
        // =========================

        // 揺れによる座標の変化
        Math::Vector2 shakeOffset = { 0.0f, 0.0f };

        // 揺れによる回転
        float shakeRotation = 0.0f;

        if (segment.isEffectPlaying) {

            const auto& params = segment.isBreakEffect
                ? breakEffect_
                : damageEffect_;

            const float progress = std::clamp(
                segment.effectTimer / params.duration,
                0.0f,
                1.0f
            );

            // 時間経過で振幅を減衰
            const float attenuation = 1.0f - progress;

            const float phase =
                segment.effectTimer *
                params.frequency *
                2.0f *
                std::numbers::pi_v<float>;

            // 横方向の揺れ
            shakeOffset.x =
                std::sin(phase) *
                params.amplitude *
                attenuation;

            // 縦方向の揺れ
            shakeOffset.y =
                std::cos(phase) *
                params.amplitude *
                attenuation * params.verticalScale;

            // 回転（度からラジアンへ変換）
            shakeRotation =
                std::sin(phase) *
                params.rotationAmplitude *
                attenuation *
                std::numbers::pi_v<float> / 180.0f;

            segment.effectTimer +=
                (std::max)(deltaTime, 0.0f);

            if (segment.effectTimer >= params.duration) {
                segment.isEffectPlaying = false;
            }
        }
        // ガラス管の中心までの距離
        const float halfWidth = segmentSize_.x * 0.5f;
        const float halfHeight = segmentSize_.y * 0.5f;

        const float cosR = std::cos(shakeRotation);
        const float sinR = std::sin(shakeRotation);

        // 中央を中心に回転するための座標補正
        const Math::Vector2 pivotOffset = {
            halfWidth -
                (halfWidth * cosR - halfHeight * sinR),

            halfHeight -
                (halfWidth * sinR + halfHeight * cosR)
        };

        // ガラス管と液体の共通座標
        const Math::Vector2 drawPosition = {
            segment.basePosition.x +
                shakeOffset.x + pivotOffset.x,

            segment.basePosition.y +
                shakeOffset.y + pivotOffset.y
        };

        segment.glass->SetPosition(drawPosition);
        segment.glass->SetRotation(shakeRotation);
        segment.glass->SetSize(segmentSize_);
        segment.glass->Update();

        // =========================
        // 内部のHP
        // =========================

        UpdateFillSprite(
            *segment.hp,
            segment.hpTextureSize,
            drawPosition,
            shakeRotation,
            segment.fillRatio
        );

        // =========================
        // ダメージ残像スプライト
        // =========================

        UpdateFillSprite(
            *segment.damageTrail,
            segment.trailTextureSize,
            drawPosition,
            shakeRotation,
            segment.trailFillRatio
        );
    }
}
// 描画
void HPGauge::Draw() {

    for (auto& segment : segments_) {

        // ① ダメージ残像
        if (segment.trailFillRatio >
            segment.fillRatio) {

            segment.damageTrail->Draw();
        }

        // ② 現在のHP
        if (segment.fillRatio > 0.0f) {

            segment.hp->Draw();
        }

        // ③ ガラス管
        segment.glass->Draw();
    }
}

void HPGauge::DrawImGui() {

#ifdef USE_IMGUI
    // =========================
// JSON保存・読み込み
// =========================

    if (ImGui::Button("Save")) {
        SaveData();
    }

    ImGui::SameLine();

    if (ImGui::Button("Reload")) {
        LoadData();
    }

    ImGui::SameLine();

    if (ImGui::Button("Reset to Default")) {
        ResetDataToDefault();
    }

    if (!deDataMessage_.empty()) {

        ImGui::Text(
            "%s", deDataMessage_.c_str()
        );
    }

    ImGui::TextDisabled("%s", config_.jsonPath.c_str());

    ImGui::Separator();

    // =========================
    // レイアウト
    // =========================

    if (ImGui::CollapsingHeader(
        "Layout",
        ImGuiTreeNodeFlags_DefaultOpen
    )) {

        ImGui::DragFloat(
            "Width",
            &segmentSize_.x,
            1.0f, 1.0f, 300.0f
        );

        ImGui::DragFloat(
            "Height",
            &segmentSize_.y,
            1.0f, 1.0f, 200.0f
        );

        ImGui::DragFloat(
            "Spacing",
            &segmentSpacing_,
            0.1f, -10.0f, 50.0f
        );

        ImGui::DragFloat(
            "Margin Top",
            &marginTop_,
            1.0f, 0.0f, 300.0f
        );
    }
    // 揺れパラメータの共通編集処理
    auto drawShakeParams = [](HitEffectParams& params) {

        ImGui::DragFloat(
            "Duration (sec)",
            &params.duration,
            0.01f, 0.01f, 2.0f
        );

        ImGui::DragFloat(
            "Amplitude (px)",
            &params.amplitude,
            0.1f, 0.0f, 30.0f
        );

        ImGui::DragFloat(
            "Vertical Scale",
            &params.verticalScale,
            0.05f, 0.0f, 5.0f
        );

        ImGui::DragFloat(
            "Rotation (deg)",
            &params.rotationAmplitude,
            0.1f, 0.0f, 45.0f
        );

        ImGui::DragFloat(
            "Frequency (Hz)",
            &params.frequency,
            0.1f, 0.0f, 60.0f
        );
        };

    // =========================
    // 通常被弾
    // =========================

    if (ImGui::CollapsingHeader(
        "Damage Shake",
        ImGuiTreeNodeFlags_DefaultOpen
    )) {

        ImGui::PushID("DamageShake");

        drawShakeParams(damageEffect_);

        if (ImGui::Button("Reset")) {
            damageEffect_ = {
                0.15f,
                2.0f,
                1.0f,
                25.0f,
                2.0f
            };
        }

        ImGui::PopID();
    }

    // =========================
    // ガラス管破損
    // =========================

    if (ImGui::CollapsingHeader(
        "Break Shake",
        ImGuiTreeNodeFlags_DefaultOpen
    )) {

        ImGui::PushID("BreakShake");

        drawShakeParams(breakEffect_);

        if (ImGui::Button("Reset")) {
            breakEffect_ = {
                0.35f,
                6.0f,
                5.0f,
                18.0f,
                0.5f
            };
        }

        ImGui::PopID();
    }

    // =========================
    // ダメージ残像
    // =========================

    if (ImGui::CollapsingHeader(
        "Damage Trail",
        ImGuiTreeNodeFlags_DefaultOpen
    )) {

        ImGui::PushID("DamageTrail");

        ImGui::DragFloat(
            "Delay (sec)",
            &trailDelay_,
            0.01f, 0.0f, 2.0f
        );

        ImGui::DragFloat(
            "Duration (sec)",
            &trailDuration_,
            0.01f, 0.01f, 3.0f
        );

        if (ImGui::Button("Reset")) {
            trailDelay_ = 0.4f;
            trailDuration_ = 0.25f;
        }

        ImGui::PopID();
    }

    // =========================
    // 全パラメータのリセット
    // =========================

    ImGui::Separator();

    if (ImGui::Button("Reset All Parameters")) {

        damageEffect_ = {
            0.15f, 2.0f, 1.0f, 25.0f, 2.0f
        };

        breakEffect_ = {
            0.35f, 6.0f, 5.0f, 18.0f, 0.5f
        };

        trailDelay_ = 0.4f;
        trailDuration_ = 0.25f;
    }

#endif
}

bool HPGauge::LoadData() {

    JsonManager::Json file;

    const bool loaded =
        JsonManager::Load(config_.jsonPath.c_str(), file, false)
        && file.is_object();

    // ファイルがない場合
    if (!loaded) {

        deDataMessage_ =
            "Load failed. Current parameters retained.";

        return false;
    }

    // コード上の初期値
    ResetParameters();

    // JSON上の初期値を反映
    if (file.contains("default") &&
        file["default"].is_object()) {

        ApplyJson(file["default"]);
    }

    // 初期値を保持
    defaultJson_ = BuildJson();

    // 保存済みの設定を上書き
    if (file.contains("current") &&
        file["current"].is_object()) {

        ApplyJson(file["current"]);
    }

    deDataMessage_ = "Loaded successfully.";

    return true;
}
bool HPGauge::SaveData() {

    JsonManager::Json file;

    file["default"] = defaultJson_;
    file["current"] = BuildJson();

    // 保存する小数を小数点以下4桁に丸める
    auto roundFloats = [](
        auto&& self,
        JsonManager::Json& json
        ) -> void {

            if (json.is_number_float()) {

                json = std::round(
                    json.get<double>() * 10000.0
                ) / 10000.0;

            }
            else if (
                json.is_object() || json.is_array()
                ) {

                for (auto& child : json) {
                    self(self, child);
                }
            }
        };

    roundFloats(roundFloats, file);

    const bool saved =
        JsonManager::Save(config_.jsonPath.c_str(), file);

    deDataMessage_ = saved
        ? "Saved successfully."
        : "Failed to save.";

    return saved;
}
void HPGauge::ResetDataToDefault() {

    ResetParameters();

    ApplyJson(defaultJson_);

    deDataMessage_ = "Reset to default.";
}
void HPGauge::UpdateFillSprite(TuboEngine::Sprite& sprite, const TuboEngine::Math::Vector2& textureSize, const TuboEngine::Math::Vector2& drawPosition, float rotation, float fillRatio)
{
    fillRatio = std::clamp(
        fillRatio, 0.0f, 1.0f
    );

    const bool drainFromLeft =
        config_.drainDirection ==
        DrainDirection::LeftToRight;

    // 表示する横幅
    const float fillWidth =
        segmentSize_.x * fillRatio;

    // 左側から削る場合のオフセット
    const float offsetX = drainFromLeft
        ? segmentSize_.x - fillWidth
        : 0.0f;

    // テクスチャの切り出し開始位置
    const float textureOffsetX = drainFromLeft
        ? textureSize.x * (1.0f - fillRatio)
        : 0.0f;

    // ガラス管の回転に合わせて座標を補正
    const Math::Vector2 position = {
        drawPosition.x + offsetX * std::cos(rotation),
        drawPosition.y + offsetX * std::sin(rotation)
    };

    sprite.SetPosition(position);
    sprite.SetRotation(rotation);

    // 表示サイズ
    sprite.SetSize({
        fillWidth,
        segmentSize_.y
        });

    // テクスチャの切り出し開始位置
    sprite.SetTextureLeftTop({
        textureOffsetX,
        0.0f
        });

    // テクスチャの切り出しサイズ
    sprite.SetTextureSize({
        textureSize.x * fillRatio,
        textureSize.y
        });

    sprite.Update();
}
JsonManager::Json HPGauge::BuildJson() const {

    // 揺れパラメータの変換
    auto buildShakeJson = [](const HitEffectParams& params) {

        return JsonManager::Json{
            { "duration", params.duration },
            { "amplitude", params.amplitude },
            { "rotationAmplitude", params.rotationAmplitude },
            { "frequency", params.frequency },
            { "verticalScale", params.verticalScale }
        };
        };

    JsonManager::Json json;

    // レイアウト
    json["layout"] = {
        { "width", segmentSize_.x },
        { "height", segmentSize_.y },
        { "spacing", segmentSpacing_ },
        { "marginTop", marginTop_ }
    };

    // 通常被弾
    json["damageShake"] =
        buildShakeJson(damageEffect_);

    // ガラス管破損
    json["breakShake"] =
        buildShakeJson(breakEffect_);

    // ダメージ残像
    json["damageTrail"] = {
        { "delay", trailDelay_ },
        { "duration", trailDuration_ }
    };

    return json;
}
void HPGauge::ApplyJson(
    const JsonManager::Json& json
) {

    if (!json.is_object()) {
        return;
    }

    // 揺れパラメータの共通読み込み
    auto readShakeJson = [](
        const JsonManager::Json& data,
        HitEffectParams& params
        ) {

            JsonManager::Read(
                data, "duration", params.duration
            );

            JsonManager::Read(
                data, "amplitude", params.amplitude
            );

            JsonManager::Read(
                data, "rotationAmplitude",
                params.rotationAmplitude
            );

            JsonManager::Read(
                data, "frequency", params.frequency
            );

            JsonManager::Read(
                data, "verticalScale", params.verticalScale
            );

            // 不正な値を防止
            params.duration = std::clamp(
                params.duration, 0.01f, 2.0f
            );

            params.amplitude = std::clamp(
                params.amplitude, 0.0f, 30.0f
            );

            params.rotationAmplitude = std::clamp(
                params.rotationAmplitude, 0.0f, 45.0f
            );

            params.frequency = std::clamp(
                params.frequency, 0.0f, 60.0f
            );

            params.verticalScale = std::clamp(
                params.verticalScale, 0.0f, 5.0f
            );
        };

    // レイアウト
    if (json.contains("layout") &&
        json["layout"].is_object()) {

        const auto& layout = json["layout"];

        JsonManager::Read(
            layout, "width", segmentSize_.x
        );

        JsonManager::Read(
            layout, "height", segmentSize_.y
        );

        JsonManager::Read(
            layout, "spacing", segmentSpacing_
        );

        JsonManager::Read(
            layout, "marginTop", marginTop_
        );

        segmentSize_.x = std::clamp(
            segmentSize_.x, 1.0f, 300.0f
        );

        segmentSize_.y = std::clamp(
            segmentSize_.y, 1.0f, 200.0f
        );

        segmentSpacing_ = std::clamp(
            segmentSpacing_, -10.0f, 50.0f
        );

        marginTop_ = std::clamp(
            marginTop_, 0.0f, 300.0f
        );
    }

    // 通常被弾
    if (json.contains("damageShake") &&
        json["damageShake"].is_object()) {

        readShakeJson(
            json["damageShake"], damageEffect_
        );
    }

    // ガラス管破損
    if (json.contains("breakShake") &&
        json["breakShake"].is_object()) {

        readShakeJson(
            json["breakShake"], breakEffect_
        );
    }

    // ダメージ残像
    if (json.contains("damageTrail") &&
        json["damageTrail"].is_object()) {

        const auto& trail = json["damageTrail"];

        JsonManager::Read(
            trail, "delay", trailDelay_
        );

        JsonManager::Read(
            trail, "duration", trailDuration_
        );

        trailDelay_ = std::clamp(
            trailDelay_, 0.0f, 2.0f
        );

        trailDuration_ = std::clamp(
            trailDuration_, 0.01f, 3.0f
        );
    }
}
void HPGauge::ResetParameters() {

    // レイアウト
    segmentSize_ = { 80.0f, 40.0f };
    segmentSpacing_ = 0.0f;
    marginTop_ = 25.0f;
    marginSide_ = 24.0f; // 追加
    // 通常被弾
    damageEffect_ = {
        0.15f,
        2.0f,
        1.0f,
        25.0f,
        2.0f
    };

    // ガラス管破損
    breakEffect_ = {
        0.35f,
        6.0f,
        5.0f,
        18.0f,
        0.5f
    };

    // ダメージ残像
    trailDelay_ = 0.08f;
    trailDuration_ = 0.25f;
}
