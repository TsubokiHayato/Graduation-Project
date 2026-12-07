#pragma once
#include "EquipmentData.h"
#include "Object3d.h"

// =========================================
//　近距離攻撃クラス
// =========================================
class AttackMelee {
public:
    // 初期化処理
    void Initialize(const MeleeAttackData& data, TuboEngine::Camera* camera);
    // 更新処理
    void Update(const TuboEngine::Transform& transform);
    // 描画処理
    void Draw();
    // ImGui
    void DrawImGui();
    // 設定反映
    void ApplySettings(const MeleeAttackData& data);
    // エネルギー出力率設定
    void SetOutputRate(float outputRate);
    // 攻撃開始
    void StartAttack();
    // 攻撃更新
    bool UpdateAttack();
    // オブジェクトの位置・回転更新
    void UpdatePosition(const TuboEngine::Transform& transform, bool useAttackPose);
    // クールタイム更新
    bool UpdateCooldown();
private:
    // 近距離攻撃データ
    MeleeAttackData data_{};
    // オブジェクト本体
    std::unique_ptr<TuboEngine::Object3d> object_;
    // 出力率適用後の最大攻撃力
    float effectivemaxdamage_;
    // ImGuiで設定編集中かどうかの変数
    bool isediting_;


    // 攻撃開始位置
    TuboEngine::Math::Vector3 startOffset_{};
    // 攻撃終了位置
    TuboEngine::Math::Vector3 endOffset_{};
    // Fキーを押しているか
    bool isAttacking_;
    // 当たり判定が有効か
    bool isHitActive_;
    // 攻撃アニメーションの経過フレーム
    int attackFrames_;
    // 攻撃アニメーションの時間
    int maxAttackFrames_;
    // クールタイムの残りフレーム
    int cooldownFrames_;
    // 振り下ろす角度
    float startAngle_;
    float endAngle_;
    // 現在の攻撃オフセット
    TuboEngine::Math::Vector3 currentOffset_{};
    // 現在の攻撃角度
    float currentAngle_;
public:
    // データ取得
    MeleeAttackData GetMeleeAttackData() const { return data_; }
    // オブジェクト取得
    TuboEngine::Object3d* GetShieldObject() const { return object_.get(); }
    // 編集中かどうか
    bool IsEditing() const { return isediting_; }
    // 現在の攻撃力を取得
    float GetDamage() const { return data_.attack.damage; }
    // 当たり判定が有効か取得
    bool IsHitActive() const { return isHitActive_; }
    // クールタイム中か
    bool IsCooldown() const { return cooldownFrames_ > 0; }
    // クールタイム残りフレーム
    int GetCooldownFrames() const { return cooldownFrames_; }
};