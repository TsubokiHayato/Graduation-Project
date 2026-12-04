#pragma once
#include "EquipmentData.h"
#include "Object3d.h"
#include "AttackRangedCollider.h"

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
private:
    // 遠距離攻撃データ
    RangedAttackData data_{};
    // ビームオブジェクト
    std::unique_ptr<TuboEngine::Object3d> object_;
    // 当たり判定
    std::unique_ptr<AttackRangedCollider> collider_;
    // 出力率適用後の最大攻撃力
    float effectivemaxdamage_;
    // ImGuiで設定編集中かどうか
    bool isediting_ = false;

    // Rキーを押している間の追従位置
    TuboEngine::Math::Vector3 chargeOffset_{};

public:
    // データ取得
    RangedAttackData GetRangedAttackData() const { return data_; }
    // オブジェクト取得
    TuboEngine::Object3d* GetRangedObject() const { return object_.get(); }
    // 編集中かどうか
    bool IsEditing() const { return isediting_; }
	// 出力率適用後の攻撃力を取得
	float GetEffectiveMaxDamage() const { return effectivemaxdamage_; }
};