#pragma once
#include "Vector3.h"
#include "Vector4.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace TuboEngine {
class Camera;
}

// =============================================================================
//  BossFxRenderer
//  ボスの攻撃エフェクトを、毎フレーム三角形を積んでまとめて描く（絵コンテ「ボス攻撃エフェクト案」）。
//    ・Begin() で空にして、攻撃ステートの DrawFx が形を積み、Draw() で描く（シーンの ParticleDraw で）
//    ・色の α は「濃さ」。加算（Blend::Add）では明るさの倍率になる
//    ・テクスチャは使わず、頂点色のグラデーションで光の玉や帯のぼかしを作る
//
//  見た目のルール（4 つの攻撃で共通）
//    ・色はボスの目・排気口と同じオレンジ系。強い所ほど白に近づける（kOrange → kHot → kWhite）
//    ・予兆の危険範囲は、地面にうっすら塗り、中心から満ちていく（WarningArea）。満ちきった瞬間が攻撃
//    ・攻撃は機体の部位（頭の発射口・肩の砲門・腕）から出す
// =============================================================================
class BossFxRenderer {
public:
	enum class Blend { Alpha, Add };

	// 色（RGB。α は使う側で入れる）
	static constexpr TuboEngine::Math::Vector4 kOrange = {1.0f, 0.45f, 0.15f, 1.0f};
	static constexpr TuboEngine::Math::Vector4 kHot = {1.0f, 0.85f, 0.6f, 1.0f};
	static constexpr TuboEngine::Math::Vector4 kRed = {1.0f, 0.18f, 0.1f, 1.0f};
	static constexpr TuboEngine::Math::Vector4 kWhite = {1.0f, 1.0f, 1.0f, 1.0f};

	// 調整値（ImGui）
	struct Params {
		float intensity = 1.0f;    // 全体の明るさ（加算の α に掛ける）
		float groundY = 0.05f;     // 地面に描くものの高さ（地面とちらつかないよう少し浮かせる）
		float warnBaseAlpha = 0.16f; // 危険範囲のうっすら塗りの濃さ
		float warnFillAlpha = 0.22f; // 満ちた部分の濃さ（加算）
		float stripeSpeed = 3.0f;  // 危険範囲の縞が中心へ流れる速さ（m/秒）
		float stripeSpan = 1.6f;   // 縞の間隔（m）
	};

	BossFxRenderer();
	~BossFxRenderer();

	void Initialize(TuboEngine::Camera* camera);
	// 積んだ形を消す（毎フレーム、形を積む前に呼ぶ）
	void Begin();
	// 積んだ形を描く（3D オブジェクトの後。シーンの ParticleDraw などで）
	void Draw();
	void DrawImGui();

	Params& GetParams() { return params_; }
	const Params& GetParams() const { return params_; }
	TuboEngine::Camera* GetCamera() const { return camera_; }

	// ---- 基本の形 ----
	void Triangle(Blend blend, const TuboEngine::Math::Vector3& p0, const TuboEngine::Math::Vector4& c0, const TuboEngine::Math::Vector3& p1,
	              const TuboEngine::Math::Vector4& c1, const TuboEngine::Math::Vector3& p2, const TuboEngine::Math::Vector4& c2);
	// p0 → p1 → p2 → p3 の順に回る四角形
	void Quad(Blend blend, const TuboEngine::Math::Vector3& p0, const TuboEngine::Math::Vector4& c0, const TuboEngine::Math::Vector3& p1,
	          const TuboEngine::Math::Vector4& c1, const TuboEngine::Math::Vector3& p2, const TuboEngine::Math::Vector4& c2,
	          const TuboEngine::Math::Vector3& p3, const TuboEngine::Math::Vector4& c3);
	void Quad(Blend blend, const TuboEngine::Math::Vector3& p0, const TuboEngine::Math::Vector3& p1, const TuboEngine::Math::Vector3& p2,
	          const TuboEngine::Math::Vector3& p3, const TuboEngine::Math::Vector4& color);

	// 水平な扇形の帯（半径 r0〜r1、角度 a0〜a1。角度は X 軸 + が 0、Z 軸 + が π/2）。高さは center.y
	// innerColor が r0 側、outerColor が r1 側の色
	void Sector(Blend blend, const TuboEngine::Math::Vector3& center, float r0, float r1, float a0, float a1,
	            const TuboEngine::Math::Vector4& innerColor, const TuboEngine::Math::Vector4& outerColor, int segments);
	// 地面（center の真下、groundY の高さ）に Sector を描く
	void GroundSector(Blend blend, const TuboEngine::Math::Vector3& center, float r0, float r1, float a0, float a1,
	                  const TuboEngine::Math::Vector4& innerColor, const TuboEngine::Math::Vector4& outerColor, int segments);
	// 地面に貼る帯（start から dir の向きに length、幅 width）
	void GroundBand(Blend blend, const TuboEngine::Math::Vector3& start, const TuboEngine::Math::Vector3& dir, float length, float width,
	                const TuboEngine::Math::Vector4& color);
	// 立ち上がった円筒の壁（衝撃波など）。下の色 → 上の色
	void Wall(const TuboEngine::Math::Vector3& center, float radius, float height, const TuboEngine::Math::Vector4& bottomColor,
	          const TuboEngine::Math::Vector4& topColor, int segments);

	// ---- 光 ----
	// 光の玉（カメラに向けた円。中心 coreColor → color → 外側で 0）。加算
	void Orb(const TuboEngine::Math::Vector3& position, float radius, const TuboEngine::Math::Vector4& color,
	         const TuboEngine::Math::Vector4& coreColor = kWhite, int segments = 14);
	// 光の帯（a → b。カメラの方へ向けた幅 width の帯で、縁ほど薄い）。加算
	void Beam(const TuboEngine::Math::Vector3& a, const TuboEngine::Math::Vector3& b, float width, const TuboEngine::Math::Vector4& color);

	// ---- 組み合わせ ----
	// 予兆の危険範囲（扇形。全周なら a1 - a0 = 2π）。fill（0〜1）で中心から満ちていく。time は縞の流れと点滅用
	void WarningArea(const TuboEngine::Math::Vector3& center, float radius, float a0, float a1, float fill, float time, int segments);

	// 色の α だけ変える
	static TuboEngine::Math::Vector4 WithAlpha(const TuboEngine::Math::Vector4& c, float a) { return {c.x, c.y, c.z, a}; }

private:
	struct Vertex {
		TuboEngine::Math::Vector3 position;
		TuboEngine::Math::Vector4 color;
	};
	// GPU 側（PSO・頂点バッファ・定数バッファ）。DirectX のヘッダーをここに持ち込まないよう cpp に置く
	struct Gpu;

	std::vector<Vertex>& List(Blend blend) { return blend == Blend::Add ? addVertices_ : alphaVertices_; }
	TuboEngine::Math::Vector4 Scale(Blend blend, const TuboEngine::Math::Vector4& c) const;

	static constexpr uint32_t kMaxVertices = 1u << 18; // 26 万頂点（約 7MB）

	TuboEngine::Camera* camera_ = nullptr;
	std::unique_ptr<Gpu> gpu_;

	std::vector<Vertex> alphaVertices_;
	std::vector<Vertex> addVertices_;
	uint32_t lastVertexCount_ = 0;
	bool overflowed_ = false;

	Params params_{};
};
