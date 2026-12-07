#pragma once
#include "EquipmentData.h"
#include "Object3d.h"

// =========================================
// 遠距離攻撃クラス
// =========================================
class AttackRanged {
public:
    // 初期化処理
    void Initialize(const RangedAttackData& data, TuboEngine::Camera* camera);
    // 更新処理
    void Update(const TuboEngine::Transform& transform);
    // 描画処理
    void Draw();
    // ImGui
    void DrawImGui();
    // 設定反映
    void ApplySettings(const RangedAttackData& data);
    // エネルギー出力率設定
    void SetOutputRate(float outputRate);   
    // オブジェクトの位置更新
    void UpdatePosition(const TuboEngine::Transform& transform);
    // 2つのオブジェクト間の方向ベクトルを取得
    TuboEngine::Math::Vector3 CalculateDirection(const TuboEngine::Math::Vector3& start, const TuboEngine::Math::Vector3& target);
    // クールタイム更新
    bool UpdateCooldown(bool isRPressed);
    // ビーム更新
    bool UpdateBeam(bool isRPressed);
    // チャージ更新
    void UpdateCharge(bool isRPressed);
    // ビーム発射
    void FireBeam();
    // ビームの長さを設定
    void SetBeamLength(float length);
private:
    // 遠距離攻撃データ
    RangedAttackData data_{};
    // ビームオブジェクト
    std::unique_ptr<TuboEngine::Object3d> object_;
    // 出力率適用後の最大攻撃力
    float effectivemaxdamage_;
    // ImGuiで設定編集中かどうか
    bool isediting_ = false;
    // Rキーを押している間の追従位置
    TuboEngine::Math::Vector3 chargeOffset_{};
    // Rキーを離したときの位置
    TuboEngine::Math::Vector3 beamPosition_{};
    // ビーム発射状態
    bool isBeamActive_ = false;
    // チャージ中かどうか
    bool isCharging_ = false;
    // チャージ時間
    int chargeFrames_ = 0;
    // クールタイムの残り時間
    int cooldownFrames_ = 0;
    // ビームの残り描画時間
    int beamFrames_ = 0;
    // ビームの始点と終点
    TuboEngine::Math::Vector3 beamStart_{};
    TuboEngine::Math::Vector3 beamEnd_{};
    // ビームの長さ
    float beamLength_ = 20.0f;
    // 前フレームのRキー状態
    bool wasRPressed_ = false;
public:
    // データ取得
    RangedAttackData GetRangedAttackData() const { return data_; }
    // オブジェクト取得
    TuboEngine::Object3d* GetRangedObject() const { return object_.get(); }
    // 編集中かどうか
    bool IsEditing() const { return isediting_; }
	// 出力率適用後の攻撃力を取得
	float GetEffectiveMaxDamage() const { return effectivemaxdamage_; }
    // チャージ中かどうか
    bool IsCharging() const { return isCharging_; }
    // チャージ時間を取得
    int GetChargeFrames() const { return chargeFrames_; }
    // クールタイムの残り時間を取得
    int GetCooldownFrames() const { return cooldownFrames_; }
    // ビーム描画の残り時間を取得
    int GetBeamFrames() const { return beamFrames_; }
    // ビームが発射中かどうか
    bool IsBeamActive() const { return beamFrames_ > 0; }
    // ビームの始点を取得
    TuboEngine::Math::Vector3 GetBeamStart() const { return beamStart_; }
    // ビームの終点を取得
    TuboEngine::Math::Vector3 GetBeamEnd() const { return beamEnd_; }
    // ビームの長さを取得
    float GetBeamLength() const { return beamLength_; }
};