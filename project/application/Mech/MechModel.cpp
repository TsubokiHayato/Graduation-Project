#include "MechModel.h"
#include "Camera.h"
#include "JsonManager.h"
#include "Matrix.h"
#include "Object3d.h"
#include <algorithm>
#include <cmath>
#include <functional>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;

namespace {
constexpr char kModelRoot[] = "Resources/Models";

// glTF（右手系）→ エンジン（左手系）。エンジンの Model / LoadAnimation と同じく X を反転する
Math::Vector3 ToEngineTranslate(const std::vector<float>& t) { return {-t[0], t[1], t[2]}; }
Math::Quaternion ToEngineRotate(const std::vector<float>& q) { return Math::Quaternion(q[0], -q[1], -q[2], q[3]); }
} // namespace

MechModel::MechModel() = default;
MechModel::~MechModel() = default;

// =============================================================================
//  読み込み
// =============================================================================
bool MechModel::Initialize(const std::string& folder, TuboEngine::Camera* camera) {
	const std::string directory = std::string(kModelRoot) + "/" + folder;
	JsonManager::Json rig;
	if (!JsonManager::Load(directory + "/rig.json", rig)) {
		return false;
	}

	// ---- ノード（親子と初期姿勢） ----
	nodes_.clear();
	for (const auto& j : rig["nodes"]) {
		Node node;
		node.name = j.value("name", std::string{});
		node.parent = j.value("parent", -1);
		node.rest.translate = ToEngineTranslate(j["translation"].get<std::vector<float>>());
		node.rest.rotate = ToEngineRotate(j["rotation"].get<std::vector<float>>());
		const std::vector<float> s = j["scale"].get<std::vector<float>>();
		node.rest.scale = {s[0], s[1], s[2]};
		nodes_.push_back(node);
	}
	// 親が先に来る順に並べる（行列を親から順に計算するため）
	nodeOrder_.clear();
	std::vector<bool> added(nodes_.size(), false);
	std::function<void(int)> addNode = [&](int index) {
		if (added[index]) {
			return;
		}
		if (nodes_[index].parent >= 0) {
			addNode(nodes_[index].parent);
		}
		added[index] = true;
		nodeOrder_.push_back(index);
	};
	for (int i = 0; i < static_cast<int>(nodes_.size()); ++i) {
		addNode(i);
	}
	nodeWorld_.assign(nodes_.size(), Math::MakeIdentity4x4());

	// ---- 部品（ノード × マテリアルの OBJ） ----
	parts_.clear();
	for (const auto& j : rig["parts"]) {
		Part part;
		part.node = j.value("node", 0);
		part.material = j.value("material", std::string{});
		const std::vector<float> c = j["color"].get<std::vector<float>>();
		part.baseColor = {c[0], c[1], c[2], c.size() > 3 ? c[3] : 1.0f};
		part.glow = j.value("glow", false);
		part.object = std::make_unique<Object3d>();
		part.object->Initialize(folder + "/" + j.value("file", std::string{}));
		part.object->SetCamera(camera);
		if (part.glow) {
			part.object->SetLightType(0); // 発光する部品はテカらせない（拡散反射のみ）
		}
		parts_.push_back(std::move(part));
	}

	// ---- アニメーション（anim.glb のノードアニメーション） ----
	animations_.clear();
	animationNames_.clear();
	const std::string animationFile = rig.value("animationFile", std::string("anim.glb"));
	for (const Animation& animation : LoadAnimations(directory, animationFile)) {
		animations_[animation.name] = animation;
		animationNames_.push_back(animation.name);
	}
	current_ = nullptr;
	previous_ = nullptr;
	currentName_.clear();
	if (HasAnimation("Idle")) {
		Play("Idle", 0.0f);
	}
	Update(0.0f);
	return true;
}

// =============================================================================
//  アニメーション
// =============================================================================
bool MechModel::Play(const std::string& name, float blendTime, bool loop, bool restart) {
	auto it = animations_.find(name);
	if (it == animations_.end()) {
		return false;
	}
	if (current_ == &it->second && !restart) {
		loop_ = loop;
		return true;
	}
	// 今の姿勢から混ぜながら切り替える
	if (current_ && blendTime > 0.0f) {
		previous_ = current_;
		previousTime_ = time_;
		previousLoop_ = loop_;
		blendTime_ = blendTime;
		blendElapsed_ = 0.0f;
	} else {
		previous_ = nullptr;
	}
	current_ = &it->second;
	currentName_ = name;
	time_ = 0.0f;
	loop_ = loop;
	return true;
}

float MechModel::GetDuration(const std::string& name) const {
	auto it = animations_.find(name);
	return it != animations_.end() ? it->second.duration : 0.0f;
}

bool MechModel::IsFinished() const { return current_ && !loop_ && time_ >= current_->duration; }

float MechModel::Advance(float time, float deltaTime, float duration, bool loop) const {
	if (duration <= 0.0f) {
		return 0.0f;
	}
	time += deltaTime;
	if (loop) {
		time = std::fmod(time, duration);
		if (time < 0.0f) {
			time += duration;
		}
		return time;
	}
	return std::clamp(time, 0.0f, duration);
}

MechModel::NodeTransform MechModel::Sample(const Animation* animation, float time, int nodeIndex) const {
	const Node& node = nodes_[nodeIndex];
	NodeTransform result = node.rest;
	if (!animation) {
		return result;
	}
	auto it = animation->nodeAnimations.find(node.name);
	if (it == animation->nodeAnimations.end()) {
		return result;
	}
	const NodeAnimation& curves = it->second;
	if (!curves.translate.keyframes.empty()) {
		result.translate = CalculateValue(curves.translate.keyframes, time);
	}
	if (!curves.rotate.keyframes.empty()) {
		result.rotate = CalculateValue(curves.rotate.keyframes, time);
	}
	if (!curves.scale.keyframes.empty()) {
		result.scale = CalculateValue(curves.scale.keyframes, time);
	}
	return result;
}

// =============================================================================
//  更新・描画
// =============================================================================
void MechModel::Update(float deltaTime) {
	const float dt = deltaTime * speed_;
	if (current_) {
		time_ = Advance(time_, dt, current_->duration, loop_);
	}
	float blendWeight = 1.0f;
	if (previous_) {
		previousTime_ = Advance(previousTime_, dt, previous_->duration, previousLoop_);
		blendElapsed_ += deltaTime;
		blendWeight = std::clamp(blendElapsed_ / blendTime_, 0.0f, 1.0f);
		if (blendWeight >= 1.0f) {
			previous_ = nullptr;
		}
	}

	// ノードの行列（親から順に。行ベクトルなので 子 = ローカル × 親）
	for (int index : nodeOrder_) {
		NodeTransform pose = Sample(current_, time_, index);
		if (previous_) {
			const NodeTransform from = Sample(previous_, previousTime_, index);
			pose.translate = Math::Vector3::Lerp(from.translate, pose.translate, blendWeight);
			pose.rotate = Math::Quaternion::Slerp(from.rotate, pose.rotate, blendWeight);
			pose.scale = Math::Vector3::Lerp(from.scale, pose.scale, blendWeight);
		}
		const Math::Matrix4x4 local = Math::MakeAffineMatrix(pose.scale, pose.rotate, pose.translate);
		const int parent = nodes_[index].parent;
		nodeWorld_[index] = parent >= 0 ? local * nodeWorld_[parent] : local;
	}

	// 部品：ノードの行列をローカル行列に、機体の位置・向きを Object3d の Transform に入れる
	for (Part& part : parts_) {
		Object3d* object = part.object.get();
		object->SetLocalMatrix(nodeWorld_[part.node]);
		object->SetPosition(position_);
		object->SetRotation({pitch_, yaw_, 0.0f});
		object->SetScale({scale_, scale_, scale_});

		float brightness = 1.0f;
		if (auto it = materialBrightness_.find(part.material); it != materialBrightness_.end()) {
			brightness = it->second;
		}
		if (part.glow) {
			brightness *= glowBoost_;
		}
		object->SetModelColor({part.baseColor.x * brightness * tint_.x, part.baseColor.y * brightness * tint_.y,
		                       part.baseColor.z * brightness * tint_.z, part.baseColor.w * tint_.w});
		object->Update();
	}
}

void MechModel::Draw() {
	if (!visible_) {
		return;
	}
	for (Part& part : parts_) {
		part.object->Draw();
	}
}

Math::Vector3 MechModel::GetNodeWorldPosition(const std::string& nodeName) const {
	for (size_t i = 0; i < nodes_.size(); ++i) {
		if (nodes_[i].name != nodeName) {
			continue;
		}
		const Math::Matrix4x4 root = Math::MakeAffineMatrix(Math::Vector3{scale_, scale_, scale_}, Math::Vector3{pitch_, yaw_, 0.0f}, position_);
		const Math::Matrix4x4 world = nodeWorld_[i] * root;
		return {world.m[3][0], world.m[3][1], world.m[3][2]};
	}
	return position_;
}

// =============================================================================
//  ImGui
// =============================================================================
void MechModel::DrawImGui(const char* label) {
#ifdef USE_IMGUI
	ImGui::PushID(label);
	ImGui::Text("%s : %s  %.2f / %.2f s  x%.2f%s", label, currentName_.c_str(), time_, GetCurrentDuration(), speed_, previous_ ? "  (blend)" : "");
	std::vector<const char*> items;
	for (const std::string& name : animationNames_) {
		items.push_back(name.c_str());
	}
	ImGui::SetNextItemWidth(180.0f);
	ImGui::Combo("##preview", &dePreviewIndex_, items.data(), static_cast<int>(items.size()));
	ImGui::SameLine();
	if (ImGui::Button("再生") && dePreviewIndex_ >= 0 && dePreviewIndex_ < static_cast<int>(animationNames_.size())) {
		Play(animationNames_[dePreviewIndex_], 0.15f, true, true);
	}
	ImGui::SameLine();
	ImGui::TextDisabled("（ゲーム側がすぐ上書きすることがあります）");
	ImGui::SliderFloat("発光の底上げ", &glowBoost_, 0.5f, 3.0f);
	ImGui::PopID();
#endif
}
