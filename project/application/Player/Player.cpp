#include "Player.h"
#include <cmath>
#include "JsonManager.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "GameTime.h"
using namespace TuboEngine;

// =========================================
// Initialize
// =========================================
void Player::Initialize(TuboEngine::Camera* camera) {
    object_ = std::make_unique<Object3d>();
    object_->Initialize("block/block.obj");
    object_->SetCamera(camera);
  
    // プレイヤ―のJsonデータ読み込みクラスの生成
    dataJson_ = std::make_unique<PlayerDataJson>();

    // JSON読み込み
    if (dataJson_->Load(data_)) {
        // Transform反映
        object_->SetPosition(data_.transform.translate);
        object_->SetRotation(data_.transform.rotate);
        object_->SetScale(data_.transform.scale);
    }
    // エネルギー管理クラスの生成、初期化
    energyoutput_ = std::make_unique<PlayerEnergyOutput>();
    energyoutput_->Initialize(data_.energy);
    // 移動処理クラスの生成、初期化
    movement_ = std::make_unique<PlayerMovement>();
    movement_->Initialize(object_.get(), data_.movement);
    // HPクラスの生成、初期化
    hp_ = std::make_unique<PlayerHP>();
    hp_->Initialize(data_.hp);

    // HPクラスの生成、初期化
    hp_ = std::make_unique<PlayerHP>();
    hp_->Initialize(data_.hp);

    // =========================
    // HPゲージの生成、初期化
    // =========================

    hpGauge_ = std::make_unique<HPGauge>();

    HPGauge::Config config;

    // 左上に配置
    config.alignment =
        HPGauge::Alignment::Left;

    // 右側から左側へ減少
    config.drainDirection =
        HPGauge::DrainDirection::RightToLeft;

    // テクスチャ
    config.glassTexture =
        "PlayerHP/Bar.png";

    config.brokenGlassTexture =
        "PlayerHP/BrokenBar.png";

    config.hpTexture =
        "PlayerHP/HP.png";

    config.damageTrailTexture =
        "PlayerHP/HPWhite.png";

    // JSON保存先
    config.jsonPath =
        "Resources/PlayerHPGauge.json";

    // 初期化
    hpGauge_->Initialize(config);
}

// =========================================
// Update
// =========================================
void Player::Update() {
    const float dt = TuboEngine::Time::DeltaTime();

    // HPの更新処理
    hp_->Update();


    // HPゲージの更新
    if (hpGauge_) {
        hpGauge_->Update(
            hp_->GetHpRatio(),
            dt
        );
    }

    // 倒されたら止まる（入力を受け付けず、移動・ダッシュもしない。HP ゲージだけ動かす）
    if (data_.state == PlayerState::Dead) {
        object_->Update();
        return;
    }

    // エネルギー配分の更新（スライダー接続中はスライダーの値を反映）
    energyoutput_->Update();

    // 移動処理関連の更新処理
    movement_->Update(energyoutput_->GetBoosterOutputRate());

    // モデル更新
    object_->Update();
}

// =========================================
// Draw
// =========================================
void Player::Draw() {
    object_->Draw();
}

void Player::DrawUI()
{
    if (hpGauge_) {
        hpGauge_->Draw();
    }
}

// =========================================
// ImGui
// =========================================
void Player::DrawImGui() {
#ifdef USE_IMGUI

    // 保存ボタン
    if (ImGui::Button("設定を保存")) {
        // エネルギーデータをPlayer側に反映
        data_.energy = energyoutput_->GetEnergyData();
        // 移動データをPlayer側に反映
        data_.movement = movement_->GetMovementData();
        // HPデータをPlayer側に反映
        data_.hp = hp_->GetPlayerHPData();

        if (dataJson_->Save(data_)) {
            ImGui::OpenPopup("保存成功");
        } else {
            ImGui::OpenPopup("保存失敗");
        }
    }

    ImGui::Separator();

    // 初期値に戻すボタン
    ImGui::BeginDisabled(!dataJson_->HasCurrent());

    if (ImGui::Button("初期設定に戻す")) {
        if (dataJson_->Reset(data_)) {
            // Object3dに反映する
            object_->SetScale(data_.transform.scale);
            object_->SetRotation(data_.transform.rotate);
            object_->SetPosition(data_.transform.translate);
        }
        // エネルギー設定を初期化
        energyoutput_->Initialize(data_.energy);
        // 移動設定を初期化
        movement_->Initialize(object_.get(), data_.movement);
        // HPデータを初期化
        hp_->Initialize(data_.hp);
    }

    ImGui::EndDisabled();
    ImGui::Separator();
    // プレイヤー状態
    ImGui::Text("プレイヤー状態");

    switch (data_.state) {
    case PlayerState::Alive:
        ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1.0f), "生存中");
        break;
    case PlayerState::Dead:
        ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f), "死亡中");
        break;
    default:
        ImGui::Text("不明");
        break;
    }

    ImGui::Separator();
    // エネルギー管理クラスのImGui
    energyoutput_->DrawImGui();
    ImGui::Separator();
    // HPのImGui
    hp_->DrawImGui(data_.state);
    ImGui::Separator();
    // 移動処理関連のImGui
    movement_->DrawImGui(energyoutput_->GetBoosterOutputRate());
#endif
}

void Player::DrawImGuiHPGauge() {

#ifdef USE_IMGUI

    if (ImGui::Begin("Player HP Gauge")) {

        if (hpGauge_) {
            hpGauge_->DrawImGui();
        }
    }

    ImGui::End();

#endif
}