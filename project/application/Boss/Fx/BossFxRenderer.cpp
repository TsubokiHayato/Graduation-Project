#include "BossFxRenderer.h"
#include "BossFxPSO.h"
#include "Camera.h"
#include "DirectXCommon.h"
#include "Matrix.h"
#include "Matrix4x4.h"
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace TuboEngine;
using Math::Vector3;
using Math::Vector4;

namespace {
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = 2.0f * kPi;
} // namespace

// Line.VS.hlsl の cbuffer と同じ並び
struct BossFxTransform {
	Math::Matrix4x4 WVP;
	Math::Matrix4x4 World;
	Math::Matrix4x4 WorldInvTranspose;
};

struct BossFxRenderer::Gpu {
	BossFxPSO pso;
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer;
	Vertex* mappedVertices = nullptr;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
	Microsoft::WRL::ComPtr<ID3D12Resource> transformBuffer;
	BossFxTransform* mappedTransform = nullptr;

	~Gpu() {
		if (vertexBuffer && mappedVertices) {
			vertexBuffer->Unmap(0, nullptr);
		}
		if (transformBuffer && mappedTransform) {
			transformBuffer->Unmap(0, nullptr);
		}
	}
};

BossFxRenderer::BossFxRenderer() = default;
BossFxRenderer::~BossFxRenderer() = default;

// =============================================================================
//  Initialize
// =============================================================================
void BossFxRenderer::Initialize(TuboEngine::Camera* camera) {
	camera_ = camera;
	if (!gpu_) {
		gpu_ = std::make_unique<Gpu>();
		gpu_->pso.Initialize();

		auto* dx = TuboEngine::DirectXCommon::GetInstance();
		const size_t vertexBytes = sizeof(Vertex) * kMaxVertices;
		gpu_->vertexBuffer = dx->CreateBufferResource(vertexBytes);
		gpu_->vertexBuffer->Map(0, nullptr, reinterpret_cast<void**>(&gpu_->mappedVertices));
		gpu_->vertexBufferView.BufferLocation = gpu_->vertexBuffer->GetGPUVirtualAddress();
		gpu_->vertexBufferView.SizeInBytes = static_cast<UINT>(vertexBytes);
		gpu_->vertexBufferView.StrideInBytes = sizeof(Vertex);

		gpu_->transformBuffer = dx->CreateBufferResource((sizeof(BossFxTransform) + 255) & ~size_t(255));
		gpu_->transformBuffer->Map(0, nullptr, reinterpret_cast<void**>(&gpu_->mappedTransform));
		gpu_->mappedTransform->WVP = Math::MakeIdentity4x4();
		gpu_->mappedTransform->World = Math::MakeIdentity4x4();
		gpu_->mappedTransform->WorldInvTranspose = Math::MakeIdentity4x4();
	}
	alphaVertices_.reserve(1u << 14);
	addVertices_.reserve(1u << 16);
	Begin();
}

void BossFxRenderer::Begin() {
	alphaVertices_.clear();
	addVertices_.clear();
}

// =============================================================================
//  Draw
//  不透明な物の後に、アルファ合成 → 加算 の順で描く
// =============================================================================
void BossFxRenderer::Draw() {
	const size_t total = alphaVertices_.size() + addVertices_.size();
	lastVertexCount_ = static_cast<uint32_t>(total);
	if (!gpu_ || !camera_ || total == 0) {
		return;
	}
	overflowed_ = total > kMaxVertices;
	const uint32_t alphaCount = static_cast<uint32_t>((std::min)(alphaVertices_.size(), size_t(kMaxVertices)));
	const uint32_t addCount = static_cast<uint32_t>((std::min)(addVertices_.size(), size_t(kMaxVertices - alphaCount)));
	// 三角形の途中で切らない
	const uint32_t alphaDraw = alphaCount - alphaCount % 3;
	const uint32_t addDraw = addCount - addCount % 3;
	if (alphaDraw > 0) {
		std::memcpy(gpu_->mappedVertices, alphaVertices_.data(), sizeof(Vertex) * alphaDraw);
	}
	if (addDraw > 0) {
		std::memcpy(gpu_->mappedVertices + alphaDraw, addVertices_.data(), sizeof(Vertex) * addDraw);
	}
	gpu_->mappedTransform->WVP = camera_->GetViewProjectionMatrix();

	ID3D12GraphicsCommandList* cmd = TuboEngine::DirectXCommon::GetInstance()->GetCommandList().Get();
	if (alphaDraw > 0) {
		gpu_->pso.SetAlphaBlend(cmd);
		cmd->SetGraphicsRootConstantBufferView(0, gpu_->transformBuffer->GetGPUVirtualAddress());
		cmd->IASetVertexBuffers(0, 1, &gpu_->vertexBufferView);
		cmd->DrawInstanced(alphaDraw, 1, 0, 0);
	}
	if (addDraw > 0) {
		gpu_->pso.SetAdditive(cmd);
		cmd->SetGraphicsRootConstantBufferView(0, gpu_->transformBuffer->GetGPUVirtualAddress());
		cmd->IASetVertexBuffers(0, 1, &gpu_->vertexBufferView);
		cmd->DrawInstanced(addDraw, 1, alphaDraw, 0);
	}
}

Vector4 BossFxRenderer::Scale(Blend blend, const Vector4& c) const {
	if (blend == Blend::Add) {
		return {c.x, c.y, c.z, std::clamp(c.w * params_.intensity, 0.0f, 4.0f)};
	}
	return {c.x, c.y, c.z, std::clamp(c.w, 0.0f, 1.0f)};
}

// =============================================================================
//  基本の形
// =============================================================================
void BossFxRenderer::Triangle(Blend blend, const Vector3& p0, const Vector4& c0, const Vector3& p1, const Vector4& c1, const Vector3& p2,
                              const Vector4& c2) {
	if (c0.w <= 0.0f && c1.w <= 0.0f && c2.w <= 0.0f) {
		return; // 見えない
	}
	std::vector<Vertex>& list = List(blend);
	list.push_back({p0, Scale(blend, c0)});
	list.push_back({p1, Scale(blend, c1)});
	list.push_back({p2, Scale(blend, c2)});
}

void BossFxRenderer::Quad(Blend blend, const Vector3& p0, const Vector4& c0, const Vector3& p1, const Vector4& c1, const Vector3& p2,
                          const Vector4& c2, const Vector3& p3, const Vector4& c3) {
	Triangle(blend, p0, c0, p1, c1, p2, c2);
	Triangle(blend, p0, c0, p2, c2, p3, c3);
}

void BossFxRenderer::Quad(Blend blend, const Vector3& p0, const Vector3& p1, const Vector3& p2, const Vector3& p3, const Vector4& color) {
	Quad(blend, p0, color, p1, color, p2, color, p3, color);
}

void BossFxRenderer::Sector(Blend blend, const Vector3& center, float r0, float r1, float a0, float a1, const Vector4& innerColor,
                            const Vector4& outerColor, int segments) {
	if (r1 <= r0 || segments <= 0 || (innerColor.w <= 0.0f && outerColor.w <= 0.0f)) {
		return;
	}
	for (int i = 0; i < segments; ++i) {
		const float b0 = a0 + (a1 - a0) * static_cast<float>(i) / segments;
		const float b1 = a0 + (a1 - a0) * static_cast<float>(i + 1) / segments;
		const float c0 = std::cos(b0), s0 = std::sin(b0), c1 = std::cos(b1), s1 = std::sin(b1);
		const Vector3 in0 = {center.x + c0 * r0, center.y, center.z + s0 * r0};
		const Vector3 out0 = {center.x + c0 * r1, center.y, center.z + s0 * r1};
		const Vector3 out1 = {center.x + c1 * r1, center.y, center.z + s1 * r1};
		const Vector3 in1 = {center.x + c1 * r0, center.y, center.z + s1 * r0};
		if (r0 <= 0.0f) {
			Triangle(blend, in0, innerColor, out0, outerColor, out1, outerColor);
		} else {
			Quad(blend, in0, innerColor, out0, outerColor, out1, outerColor, in1, innerColor);
		}
	}
}

void BossFxRenderer::GroundSector(Blend blend, const Vector3& center, float r0, float r1, float a0, float a1, const Vector4& innerColor,
                                  const Vector4& outerColor, int segments) {
	Sector(blend, {center.x, params_.groundY, center.z}, r0, r1, a0, a1, innerColor, outerColor, segments);
}

void BossFxRenderer::GroundBand(Blend blend, const Vector3& start, const Vector3& dir, float length, float width, const Vector4& color) {
	if (length <= 0.0f || width <= 0.0f) {
		return;
	}
	const Vector3 d = {dir.x, 0.0f, dir.z};
	const float len = d.Length();
	if (len < 1e-5f) {
		return;
	}
	const Vector3 f = d / len;
	const Vector3 side = Vector3{-f.z, 0.0f, f.x} * (width * 0.5f);
	const Vector3 s = {start.x, params_.groundY, start.z};
	const Vector3 e = s + f * length;
	Quad(blend, s + side, e + side, e - side, s - side, color);
}

void BossFxRenderer::Wall(const Vector3& center, float radius, float height, const Vector4& bottomColor, const Vector4& topColor, int segments) {
	if (radius <= 0.0f || height <= 0.0f || segments <= 0) {
		return;
	}
	const float y0 = center.y;
	const float y1 = center.y + height;
	for (int i = 0; i < segments; ++i) {
		const float b0 = kTwoPi * static_cast<float>(i) / segments;
		const float b1 = kTwoPi * static_cast<float>(i + 1) / segments;
		const float x0 = center.x + std::cos(b0) * radius, z0 = center.z + std::sin(b0) * radius;
		const float x1 = center.x + std::cos(b1) * radius, z1 = center.z + std::sin(b1) * radius;
		Quad(Blend::Add, {x0, y0, z0}, bottomColor, {x1, y0, z1}, bottomColor, {x1, y1, z1}, topColor, {x0, y1, z0}, topColor);
	}
}

// =============================================================================
//  光
// =============================================================================
void BossFxRenderer::Orb(const Vector3& position, float radius, const Vector4& color, const Vector4& coreColor, int segments) {
	if (!camera_ || radius <= 0.0f || color.w <= 0.0f || segments < 3) {
		return;
	}
	// カメラの右・上（ワールド行列の 0 行・1 行）
	const Math::Matrix4x4& cw = camera_->GetWorldMatrix();
	const Vector3 right = {cw.m[0][0], cw.m[0][1], cw.m[0][2]};
	const Vector3 up = {cw.m[1][0], cw.m[1][1], cw.m[1][2]};
	const float coreR = radius * 0.35f;
	const Vector4 core = {coreColor.x, coreColor.y, coreColor.z, color.w};
	const Vector4 edge = WithAlpha(color, 0.0f);
	for (int i = 0; i < segments; ++i) {
		const float b0 = kTwoPi * static_cast<float>(i) / segments;
		const float b1 = kTwoPi * static_cast<float>(i + 1) / segments;
		const Vector3 d0 = right * std::cos(b0) + up * std::sin(b0);
		const Vector3 d1 = right * std::cos(b1) + up * std::sin(b1);
		// 芯（白）→ 色
		Triangle(Blend::Add, position, core, position + d0 * coreR, color, position + d1 * coreR, color);
		// 色 → 外側で消える
		Quad(Blend::Add, position + d0 * coreR, color, position + d0 * radius, edge, position + d1 * radius, edge, position + d1 * coreR, color);
	}
}

void BossFxRenderer::Beam(const Vector3& a, const Vector3& b, float width, const Vector4& color) {
	if (!camera_ || width <= 0.0f || color.w <= 0.0f) {
		return;
	}
	const Vector3 dir = b - a;
	const float len = dir.Length();
	if (len < 1e-5f) {
		return;
	}
	// 帯の横向き = ビームの向き × カメラへの向き（帯の面がカメラの方を向く）
	const Vector3 mid = (a + b) * 0.5f;
	Vector3 toCam = camera_->GetTranslate() - mid;
	Vector3 side = Vector3::Cross(dir, toCam);
	if (side.Length() < 1e-5f) {
		side = Vector3::Cross(dir, {0.0f, 1.0f, 0.0f});
		if (side.Length() < 1e-5f) {
			return;
		}
	}
	side = Vector3::Normalize(side) * (width * 0.5f);
	const Vector4 edge = WithAlpha(color, 0.0f);
	// 中心が濃く、両端で消える
	Quad(Blend::Add, a + side, edge, b + side, edge, b, color, a, color);
	Quad(Blend::Add, a, color, b, color, b - side, edge, a - side, edge);
}

// =============================================================================
//  予兆の危険範囲
//    うっすら塗り（点滅）＋ 中心から満ちていく濃い塗り ＋ 満ちていく前線 ＋ 外縁の帯 ＋ 中心へ流れる縞（＋扇なら両端の線）
// =============================================================================
void BossFxRenderer::WarningArea(const Vector3& center, float radius, float a0, float a1, float fill, float time, int segments) {
	if (radius <= 0.0f) {
		return;
	}
	fill = std::clamp(fill, 0.0f, 1.0f);
	// うっすら塗り（アルファ合成。地面の色を少しオレンジに寄せる）
	const float base = params_.warnBaseAlpha + 0.05f * std::sin(time * 18.0f);
	GroundSector(Blend::Alpha, center, 0.0f, radius, a0, a1, WithAlpha(kOrange, base), WithAlpha(kOrange, base), segments);
	// 満ちた部分
	if (fill > 0.0f) {
		const float r = radius * fill;
		GroundSector(Blend::Add, center, 0.0f, r, a0, a1, WithAlpha(kOrange, params_.warnFillAlpha * 0.6f), WithAlpha(kOrange, params_.warnFillAlpha),
		             segments);
		// 前線（外側ほど明るい細い帯）
		const float front = (std::min)(0.45f, r);
		GroundSector(Blend::Add, center, r - front, r, a0, a1, WithAlpha(kHot, 0.0f), WithAlpha(kHot, 0.9f), segments);
	}
	// 外縁
	const float rim = (std::min)(0.3f, radius * 0.1f);
	GroundSector(Blend::Add, center, radius - rim, radius, a0, a1, WithAlpha(kRed, 0.5f), WithAlpha(kRed, 1.0f), segments);
	// 縞（中心へ流れる）
	const float span = (std::max)(params_.stripeSpan, 0.2f);
	float r = radius - std::fmod(time * params_.stripeSpeed, span);
	while (r > 0.6f) {
		GroundSector(Blend::Add, center, (std::max)(0.0f, r - 0.3f), r, a0, a1, WithAlpha(kOrange, 0.0f), WithAlpha(kOrange, 0.14f), segments);
		r -= span;
	}
	// 扇なら両端の線
	if (a1 - a0 < kTwoPi - 1e-3f) {
		for (float a : {a0, a1}) {
			GroundBand(Blend::Add, center, {std::cos(a), 0.0f, std::sin(a)}, radius, 0.12f, WithAlpha(kRed, 1.0f));
		}
	}
}

// =============================================================================
//  ImGui
// =============================================================================
void BossFxRenderer::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Text("頂点 : %u / %u%s", lastVertexCount_, kMaxVertices, overflowed_ ? "  (あふれ)" : "");
	ImGui::SliderFloat("明るさ", &params_.intensity, 0.0f, 3.0f);
	ImGui::DragFloat("地面からの高さ", &params_.groundY, 0.005f, 0.0f, 0.5f);
	ImGui::SliderFloat("危険範囲の薄塗り", &params_.warnBaseAlpha, 0.0f, 1.0f);
	ImGui::SliderFloat("危険範囲の満ち", &params_.warnFillAlpha, 0.0f, 1.0f);
	ImGui::DragFloat("縞の速さ", &params_.stripeSpeed, 0.05f, 0.0f, 20.0f);
	ImGui::DragFloat("縞の間隔", &params_.stripeSpan, 0.05f, 0.2f, 10.0f);
#endif
}
