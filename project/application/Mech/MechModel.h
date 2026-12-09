#pragma once
#include "Animation.h"
#include "Matrix4x4.h"
#include "Quaternion.h"
#include "Vector3.h"
#include "Vector4.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace TuboEngine {
class Camera;
class Object3d;
}

// =============================================================================
//  MechModel
//  部品が親子で動く機体モデル（プレイヤー機・ボス）を描く。
//
//  エンジンの Model は 1 ファイル = 1 メッシュ・1 マテリアルで、ノードの階層も使わないので、
//  tools/mech_glb_to_parts.py で glb を「ノード × マテリアル」ごとの OBJ と rig.json に分けておき、
//  ここで部品ごとに Object3d を作って、ノードの行列（SetLocalMatrix）で動かす。
//
//  ・アニメーションは同じフォルダの anim.glb をエンジンの LoadAnimations で読む（ノードアニメーション）
//  ・アニメーションの切り替えは、前の姿勢と混ぜながら（クロスフェード）
//  ・色はマテリアル名ごとに変えられる（発光の強さ・点滅など）。全体に掛ける色（SetTint）もある
//  ・座標は rig の原点（機体中心の真下の地面）。正面は +Z
// =============================================================================
class MechModel {
public:
	MechModel();
	~MechModel();

	// folder は Resources/Models からのフォルダ名（例: "mech_player"）。読めなければ false
	bool Initialize(const std::string& folder, TuboEngine::Camera* camera);

	// アニメーションを進めて、部品の行列を更新する
	void Update(float deltaTime);
	void Draw();

	// ---- 置き方 ----
	void SetPosition(const TuboEngine::Math::Vector3& position) { position_ = position; }
	void SetYaw(float yaw) { yaw_ = yaw; }
	// 前後の傾き（ラジアン。+ で前へ倒れる。足元を軸に回る）。倒されたときの演出用
	void SetPitch(float pitch) { pitch_ = pitch; }
	void SetScale(float scale) { scale_ = scale; }
	const TuboEngine::Math::Vector3& GetPosition() const { return position_; }
	void SetVisible(bool visible) { visible_ = visible; }

	// ---- アニメーション ----
	// 名前で再生する。同じアニメーションを再生中なら何もしない（restart = true なら最初から）
	bool Play(const std::string& name, float blendTime = 0.15f, bool loop = true, bool restart = false);
	void SetSpeed(float speed) { speed_ = speed; }
	float GetSpeed() const { return speed_; }
	const std::string& GetCurrentName() const { return currentName_; }
	float GetTime() const { return time_; }
	float GetDuration(const std::string& name) const;
	float GetCurrentDuration() const { return current_ ? current_->duration : 0.0f; }
	// ループしない再生が最後まで行ったか
	bool IsFinished() const;
	bool HasAnimation(const std::string& name) const { return animations_.contains(name); }
	const std::vector<std::string>& GetAnimationNames() const { return animationNames_; }

	// ---- 色 ----
	// 全部品に掛ける色（白で元の色）
	void SetTint(const TuboEngine::Math::Vector4& tint) { tint_ = tint; }
	// マテリアルごとの明るさ（元の色に掛ける。1 で元の色、0 で黒）
	void SetMaterialBrightness(const std::string& material, float brightness) { materialBrightness_[material] = brightness; }
	// 発光する部品（glb の emissive があるもの）の明るさの底上げ（ライティングで暗くならないように）
	void SetGlowBoost(float boost) { glowBoost_ = boost; }

	// ---- ノード ----
	// ノードの、ワールドでの位置（エフェクトの発生位置など）。Update の後に呼ぶ。無ければ機体の位置
	TuboEngine::Math::Vector3 GetNodeWorldPosition(const std::string& nodeName) const;

	// ImGui（アニメーションの確認）
	void DrawImGui(const char* label);

private:
	struct NodeTransform {
		TuboEngine::Math::Vector3 translate{0.0f, 0.0f, 0.0f};
		TuboEngine::Math::Quaternion rotate{};
		TuboEngine::Math::Vector3 scale{1.0f, 1.0f, 1.0f};
	};
	struct Node {
		std::string name;
		int parent = -1;
		NodeTransform rest; // アニメーションが動かさない要素は、この初期姿勢のまま
	};
	struct Part {
		int node = 0;
		std::string material;
		TuboEngine::Math::Vector4 baseColor{1.0f, 1.0f, 1.0f, 1.0f};
		bool glow = false;
		std::unique_ptr<TuboEngine::Object3d> object;
	};

	// アニメーションの time 秒での、ノードの姿勢
	NodeTransform Sample(const TuboEngine::Animation* animation, float time, int nodeIndex) const;
	float Advance(float time, float deltaTime, float duration, bool loop) const;

	std::vector<Node> nodes_;
	std::vector<int> nodeOrder_;                         // 親が先に来る順
	std::vector<TuboEngine::Math::Matrix4x4> nodeWorld_; // 機体の原点から見たノードの行列
	std::vector<Part> parts_;

	std::map<std::string, TuboEngine::Animation> animations_;
	std::vector<std::string> animationNames_;
	const TuboEngine::Animation* current_ = nullptr;
	const TuboEngine::Animation* previous_ = nullptr;
	std::string currentName_;
	float time_ = 0.0f;
	float previousTime_ = 0.0f;
	bool loop_ = true;
	bool previousLoop_ = true;
	float blendTime_ = 0.0f;
	float blendElapsed_ = 0.0f;
	float speed_ = 1.0f;

	TuboEngine::Math::Vector3 position_{0.0f, 0.0f, 0.0f};
	float yaw_ = 0.0f;
	float pitch_ = 0.0f;
	float scale_ = 1.0f;
	bool visible_ = true;
	TuboEngine::Math::Vector4 tint_{1.0f, 1.0f, 1.0f, 1.0f};
	std::map<std::string, float> materialBrightness_;
	float glowBoost_ = 1.4f;

	// ImGui の確認用
	int dePreviewIndex_ = -1;
};
