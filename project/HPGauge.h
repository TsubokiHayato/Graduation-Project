#pragma once

#include "Sprite.h"
#include "Vector2.h"
#include <array>
#include <memory>
#include "TextureManager.h"
#include "JsonManager.h"
#include <string>

class HPGauge {
public:

    // ゲージの配置
    enum class Alignment {
        Left,
        Center,
        Right
    };

    // HPの減少方向
    enum class DrainDirection {
        LeftToRight,
        RightToLeft
    };

    // 初期化時の設定
    struct Config {

        // 配置
        Alignment alignment = Alignment::Center;

        // HPの減少方向
        DrainDirection drainDirection =
            DrainDirection::RightToLeft;

        // テクスチャ
        std::string glassTexture;
        std::string brokenGlassTexture;
        std::string hpTexture;
        std::string damageTrailTexture;

        // JSON保存先
        std::string jsonPath;
    };

    // 初期化
    void Initialize(const Config& config);

    // 更新
    void Update(float hpRatio, float deltaTime);

    // 描画
    void Draw();

    // ImGuiによるパラメータ調整
    void DrawImGui();

    // JSONの読み込み
    bool LoadData();

    // JSONへの保存
    bool SaveData();

    // 初期値に戻す
    void ResetDataToDefault();

    // 充填率に応じてスプライトを更新
    void UpdateFillSprite(
        TuboEngine::Sprite& sprite,
        const TuboEngine::Math::Vector2& textureSize,
        const TuboEngine::Math::Vector2& drawPosition,
        float rotation,
        float fillRatio
    );

private:
    // JSONの生成
    TuboEngine::JsonManager::Json BuildJson() const;

    // JSONの適用
    void ApplyJson(
        const TuboEngine::JsonManager::Json& json
    );

    // コード上の初期値に戻す
    void ResetParameters();

    // JSONに保存されている初期値
    TuboEngine::JsonManager::Json defaultJson_;

    // 保存・読み込み結果の表示用
    std::string deDataMessage_;

    // セグメント数
    static constexpr int kSegmentCount = 10;

    // セグメントの情報
    struct Segment {
        // ガラス管
        std::unique_ptr<TuboEngine::Sprite> glass;

        // 内部のHP
        std::unique_ptr<TuboEngine::Sprite> hp;

        // 基準座標
        TuboEngine::Math::Vector2 basePosition{};

        // HPテクスチャの元サイズ
        TuboEngine::Math::Vector2 hpTextureSize{};

        // セグメント内のHP充填率（0.0～1.0）
        float fillRatio = 1.0f;

        // ガラス管の破損状態
        bool isBroken = false;

        // 演出の経過時間
        float effectTimer = 0.0f;

        // 演出中か
        bool isEffectPlaying = false;

        // 破損演出か
        bool isBreakEffect = false;

        // ダメージ残像用スプライト
        std::unique_ptr<TuboEngine::Sprite> damageTrail;

        // 残像テクスチャの元サイズ
        TuboEngine::Math::Vector2 trailTextureSize{};

        // 残像の現在の充填率
        float trailFillRatio = 1.0f;

        // 線形補間の開始時の充填率
        //float trailStartRatio = 1.0f;

        // 残像演出の経過時間
        //float trailTimer = 0.0f;
    };

    // セグメントの配列
    std::array<Segment, kSegmentCount> segments_;

    // セグメントの表示サイズ
    TuboEngine::Math::Vector2 segmentSize_ = {};

    // セグメント間隔
    float segmentSpacing_{};

    // 画面上端からの距離
    float marginTop_{};


    // 被弾演出のパラメータ
    struct HitEffectParams {
        float duration;
        float amplitude;
        float rotationAmplitude;
        float frequency;
        float verticalScale;
    };

    // 通常被弾
    HitEffectParams damageEffect_ = {};

    // ガラス管破損
    HitEffectParams breakEffect_ = {};

    // 前フレームのHP割合
    float previousHpRatio_ = 1.0f;

    // ゲージ全体の残像割合
    float trailHpRatio_ = 1.0f;

    // 残像補間の開始位置
    float trailStartHpRatio_ = 1.0f;

    // 残像演出の経過時間
    float trailTimer_ = 0.0f;

    // 残像の維持時間
    float trailDelay_{};

    // 残像の補間時間
    float trailDuration_{};

    // 初期化設定
    Config config_;

    // 画面左右端からの余白
    float marginSide_{};
};