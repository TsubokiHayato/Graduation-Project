#pragma once
#include "Collider.h"

class AttackRangedCollider : public Collider {
public:
    // 中心座標を取得
    TuboEngine::Math::Vector3 GetCenterPosition() const override {
        return centerPosition_;
    }

    // 中心座標を設定
    void SetCenterPosition(const TuboEngine::Math::Vector3& position) {
        centerPosition_ = position;
    }

    // 衝突時の処理
    void OnCollision(Collider* other) override {
        // ひとまず衝突確認用
        // 必要になったらここに処理を追加する
    }

private:
    TuboEngine::Math::Vector3 centerPosition_{};
};