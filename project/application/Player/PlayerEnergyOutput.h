#pragma once
#include "PlayerData.h"
#include <array>
#include <cstdint>

// プレイヤ―のエネルギー管理クラス
class PlayerEnergyOutput {
public:
    // 初期化処理    
    void Initialize(const PlayerEnergyData& energyData);
    // 更新処理
    void Update();
    // ImGui
    void DrawImGui();
private:
    // スライダーの値の比率でエネルギー配分を決める（合計は常に maxenergy）。3本なら シールド/遠距離/ブースター
    void ApplySliderInput();
    // 1〜4 の長押しでエネルギー配分を決める（企画書 v2「1-3. 配分の仮入力（長押し方式）」）
    //   押している部位は riseRate で上がり、1 つでも押していれば他は fallRate で下がる。
    //   何も押していないときは全部位が neutral へ returnRate で戻る。配分 ＝ 各値 ÷ 合計
    //   最初にキーを押すまでは何もしない（JSON / ImGui で決めた配分のまま）
    void ApplyKeyHoldInput();
    // 近距離攻撃を止めている間（MeleeFeature.h）、近距離の出力を 0 にして残りの 3 部位へ割合どおりに配り直す
    void RemoveMeleeOutput();

    // プレイヤーのエネルギーデータ
    PlayerEnergyData energyData_{};
    // マイコンのスライダー（3本 or 4本）で配分を操作するか（未接続の時は JSON / ImGui の値のまま）
    bool useSlider_ = true;

    // 長押し方式（スライダーが無いときの仮入力）。並びはスライダーと同じ 0:シールド 1:近距離 2:遠距離 3:ブースター
    struct KeyHoldParams {
        float riseRate = 1.6f;   // 押している部位が上がる速さ（/秒）
        float fallRate = 1.2f;   // 押していない部位が下がる速さ（/秒）
        float neutral = 0.5f;    // 何も押していないときに戻る値
        float returnRate = 0.8f; // neutral へ戻る速さ（/秒）
    };
    KeyHoldParams keyHold_{};
    bool useKeyHold_ = true;                         // 1〜4 の長押しを使うか
    bool keyHoldActive_ = false;                     // 一度でもキーを押した（ここから長押し方式で配分を決める）
    std::array<float, 4> keyValues_ = {0.5f, 0.5f, 0.5f, 0.5f};
    uint32_t heldMask_ = 0;                          // 今押している部位（bit0=シールド … bit3=ブースター）
public:
    // スライダー操作の ON/OFF
    void SetUseSlider(bool use) { useSlider_ = use; }
    // 今スライダーで配分を操作しているか（ON かつ接続中）
    bool IsSliderControlled() const;
    // 1〜4 の長押しで今押している部位（bit0=シールド, bit1=近距離, bit2=遠距離, bit3=ブースター）
    uint32_t GetHeldMask() const { return heldMask_; }
    // エネルギーデータ取得
    const PlayerEnergyData& GetEnergyData() const { return energyData_; }
	// ブースター出力率取得（0.0～1.0）
    float GetBoosterOutputRate() const { return energyData_.booster / 100.0f; }
    // シールド出力率取得（0.0～1.0）
    float GetShieldOutputRate() const { return energyData_.shield / 100.0f; }
    // 近距離攻撃出力率取得（0.0～1.0）
    float GetFightOutputRate() const { return energyData_.fight / 100.0f; }
    // 遠距離攻撃出力率取得（0.0～1.0）
    float GetBeamOutputRate() const { return energyData_.beam / 100.0f; }
};