#pragma once
#include "Vector2.h"
#include "Vector4.h"

// =========================================
// レティクルの見た目の設定（ImGui で調整し、Reticle.json に保存する）
// 初期化子の値は、JSON が無いときに使う既定値
// =========================================
struct ReticleData {
    // ---- 形 ----
    TuboEngine::Math::Vector2 center = {640.0f, 360.0f}; // ロックオンしていないときの位置（画面座標）
    float innerradius = 110.0f;    // 内側の円の半径
    float innerthickness = 1.5f;  // 内側の円の太さ
    float crosssize = 28.0f;      // 中心の「＋」の長さ
    float crossthickness = 2.0f;  // 中心の「＋」の太さ
    float gaugeradius = 140.0f;    // 出力ゲージの円弧の半径
    float gaugethickness = 5.0f;  // 出力ゲージの太さ
    float gap = 4.0f;             // 部位と部位のすき間（度）
    float arrowsize = 14.0f;      // 矢じりの辺の長さ
    float segment = 2.0f;         // 円弧を作るバー1本あたりの角度（度）
    float followspeed = 12.0f;    // 表示が目標に追従する速さ
    float outlinewidth = 1.0f;    // 縁取りの太さ（片側, px）

    // ---- 色 ----
    TuboEngine::Math::Vector4 basecolor = {1.0f, 1.0f, 1.0f, 0.95f};    // 円と「＋」の色
    TuboEngine::Math::Vector4 trackcolor = {0.6f, 0.6f, 0.6f, 0.35f};   // 100% 分の土台の輪
    TuboEngine::Math::Vector4 outlinecolor = {0.0f, 0.0f, 0.0f, 0.7f};  // 縁取りの色
    TuboEngine::Math::Vector4 meleecolor = {1.00f, 0.80f, 0.10f, 1.0f};   // 近接（黄）
    TuboEngine::Math::Vector4 rangedcolor = {0.20f, 0.85f, 0.30f, 1.0f};  // 遠距離（緑）
    TuboEngine::Math::Vector4 shieldcolor = {0.20f, 0.60f, 1.00f, 1.0f};  // シールド（青）
    TuboEngine::Math::Vector4 boostercolor = {1.00f, 0.25f, 0.20f, 1.0f}; // ブースター（赤）

    // ---- ロックオン ----
    float movespeed = 14.0f;       // レティクルが敵へ／中央へ動く速さ
    float lockonspeed = 8.0f;      // 角かっこが閉じる速さ
    float bracketradius = 200.0f;   // ロック完了時の角かっこの中心からの距離
    float bracketlength = 40.0f;   // 角かっこ1辺の長さ
    float bracketthickness = 2.5f; // 角かっこの太さ
    float screenmargin = 220.0f;    // 画面外の敵を指すとき、画面の端から離す距離
    TuboEngine::Math::Vector4 lockoncolor = {1.0f, 0.2f, 0.2f, 1.0f};

    // ---- 遠距離攻撃のゲージ（内側の円）----
    float rangedthickness = 4.0f;                                              // ゲージの太さ
    TuboEngine::Math::Vector4 rangedreadycolor = {0.20f, 0.85f, 0.30f, 0.55f}; // 撃てる（一周、うすい緑）
    TuboEngine::Math::Vector4 rangedchargecolor = {0.35f, 1.00f, 0.45f, 1.0f}; // ためている
    TuboEngine::Math::Vector4 rangedfullcolor = {0.85f, 1.00f, 0.90f, 1.0f};   // ためきった・撃っている
    TuboEngine::Math::Vector4 rangedcooldowncolor = {0.55f, 0.60f, 0.62f, 0.8f}; // 冷却中（灰色で満ちていく）
};
