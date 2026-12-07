#pragma once
#include "DirectXCommon.h"

// =============================================================================
//  BossFxPSO
//  ボスの攻撃エフェクト（BossFxRenderer）用のパイプライン。
//  頂点は「位置＋色」だけ（エンジンの Line シェーダーをそのまま使う）で、三角形リストで描く。
//    ・通常のアルファ合成 / 加算合成 の 2 つ
//    ・裏面も描く（地面の板・カメラに向けた帯のどちらの向きでも見えるように）
//    ・深度は比較だけで書き込まない（機体の後ろは隠れ、エフェクト同士は重なって明るくなる）
//    ・描画先のαは変えない（BoosterParticlePSO と同じ。Game ウィンドウで黒く抜けないように）
// =============================================================================
class BossFxPSO {
public:
	void Initialize();
	void SetAlphaBlend(ID3D12GraphicsCommandList* cmd);
	void SetAdditive(ID3D12GraphicsCommandList* cmd);

private:
	void CreateRootSignature();
	Microsoft::WRL::ComPtr<ID3D12PipelineState> CreatePipeline(D3D12_BLEND srcBlend, D3D12_BLEND destBlend);
	void Set(ID3D12GraphicsCommandList* cmd, ID3D12PipelineState* pipeline);

	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> alphaBlendPipeline_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> additivePipeline_;
};
