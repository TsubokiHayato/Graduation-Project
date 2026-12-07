#pragma once
#include "EquipmentData.h"
#include "Object3d.h"
#include <algorithm>
#include <memory>

class BossFxRenderer;

// =========================================
// 遠距離攻撃クラス
// =========================================
class AttackRanged {
public:
    AttackRanged();
    ~AttackRanged();
    // 初期化処理
    void Initialize(const RangedAttackData& data, TuboEngine::Camera* camera);
    // 更新処理
    void Update(const TuboEngine::Transform& transform);
    // 描画処理
    void Draw();
    // ビームの描画（光の帯。3D オブジェクトの後、シーンの ParticleDraw で呼ぶ）
    void DrawEffects();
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

    // ---- 狙い ----
    // 撃つ先（ボスの背中のコアなど。毎フレーム入れる）。入れていないときは +Z へ beamLength_ だけ伸ばす
    void SetTarget(const TuboEngine::Math::Vector3& target) { target_ = target; hasTarget_ = true; }
    void ClearTarget() { hasTarget_ = false; }
    // 撃つ位置（機体の砲口など。毎フレーム入れる）。入れていないときはプレイヤーの位置
    void SetMuzzle(const TuboEngine::Math::Vector3& muzzle) { muzzle_ = muzzle; hasMuzzle_ = true; }
    void ClearMuzzle() { hasMuzzle_ = false; }

    // ---- 当たり判定（シーンがボスと判定して使う）----
    // 撃っている間、まだこの 1 発が当たっていなければ true を返して「当たった」にする（1 発で 1 回だけ）
    bool ConsumeHit();
    // この 1 発がもう当たったか
    bool HasHitThisShot() const { return hitThisShot_; }
    // ビームの終点を当たった位置で止める（描画用。毎フレーム Update の後に呼ぶ）
    void SetBeamEnd(const TuboEngine::Math::Vector3& end) { beamEnd_ = end; }
private:
    // ビームの始点（撃つ位置）と終点（狙い）を今の位置で決め直す
    void AimBeam();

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
    // 狙い（SetTarget / SetMuzzle）
    TuboEngine::Math::Vector3 target_{};
    bool hasTarget_ = false;
    TuboEngine::Math::Vector3 muzzle_{};
    bool hasMuzzle_ = false;
    // 今フレームの撃つ位置（砲口、無ければプレイヤーの位置）
    TuboEngine::Math::Vector3 origin_{};
    // この 1 発がもう当たったか（FireBeam で戻す）
    bool hitThisShot_ = false;

    // ---- ビームの見た目（太さ）----
    //   太さは撃った瞬間の遠距離の出力で決まる（出力 0% で minWidth、100% で maxWidth）。
    //   撃った瞬間にふくらんで（openTime）、終わりに細くなって消える（closeRate）
    struct BeamLook {
        float minWidth = 0.2f;        // 出力 0% の太さ（m）
        float maxWidth = 1.6f;        // 出力 100% の太さ（m）
        float openTime = 0.08f;       // 撃った瞬間に太くなるまで（秒）
        float openOvershoot = 1.35f;  // 撃った瞬間に一度だけ太くなる倍率
        float closeRate = 0.25f;      // 撃つ時間のうち、最後のこの割合で細くなって消える
        float pulseAmount = 0.08f;    // 撃っている間の太さのゆらぎ
        float pulseSpeed = 30.0f;
        float glowScale = 1.0f;       // 外側の光（太さの倍率）
        float midScale = 0.55f;       // 中間の光
        float coreScale = 0.22f;      // 芯（白）
        TuboEngine::Math::Vector4 glowColor = {0.2f, 0.75f, 1.0f, 0.45f};
        TuboEngine::Math::Vector4 midColor = {0.5f, 0.9f, 1.0f, 0.8f};
        TuboEngine::Math::Vector4 coreColor = {1.0f, 1.0f, 1.0f, 1.0f};
        float muzzleScale = 1.3f;     // 砲口の光の玉（太さの倍率）
        float endScale = 1.1f;        // 終点（当たった所）の光の玉
        float chargeScale = 0.6f;     // ためている間の砲口の光（今の出力での太さ × この倍率まで大きくなる）
        bool drawLine = false;        // 前の線（LineManager）も出す（確認用）
    };
    BeamLook look_{};
    // 今の出力（0〜1。SetOutputRate）
    float outputRate_ = 0.0f;
    // 撃った瞬間の太さ（この 1 発の太さ）
    float shotWidth_ = 0.0f;
    // 撃ってからの時間（秒）
    float beamTime_ = 0.0f;
    // ゆらぎ・ちらつき用の時間
    float fxTime_ = 0.0f;
    // 光の帯を描く
    std::unique_ptr<BossFxRenderer> fx_;
    // 今の出力でのビームの太さ
    float GetWidthForOutput(float rate) const { return look_.minWidth + (look_.maxWidth - look_.minWidth) * rate; }
    // 撃っている時間の中での太さの倍率（ふくらむ → ゆらぐ → 細くなる）
    float GetBeamWidthScale() const;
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
    // クールタイム中かどうか
    bool IsCoolingDown() const { return cooldownFrames_ > 0; }
    // ためた割合（0→1。1 でたまりきって、離すと撃てる）
    float GetChargeRatio() const { return data_.attack.startupframes > 0 ? (std::min)(static_cast<float>(chargeFrames_) / static_cast<float>(data_.attack.startupframes), 1.0f) : 1.0f; }
    // 撃っている残り（1→0）
    float GetBeamRemainRatio() const { return data_.attack.activeframes > 0 ? static_cast<float>(beamFrames_) / static_cast<float>(data_.attack.activeframes) : 0.0f; }
    // クールタイムの進み（0→1。1 で撃てる）
    float GetCooldownProgress() const { return data_.attack.recoveryframes > 0 ? 1.0f - static_cast<float>(cooldownFrames_) / static_cast<float>(data_.attack.recoveryframes) : 1.0f; }
    // ビームの始点を取得
    TuboEngine::Math::Vector3 GetBeamStart() const { return beamStart_; }
    // ビームの終点を取得
    TuboEngine::Math::Vector3 GetBeamEnd() const { return beamEnd_; }
    // ビームの長さを取得
    float GetBeamLength() const { return beamLength_; }
    // 今のビームの太さ（撃っていないときは 0）
    float GetBeamWidth() const { return beamFrames_ > 0 ? shotWidth_ * GetBeamWidthScale() : 0.0f; }
};