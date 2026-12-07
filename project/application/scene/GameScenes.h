#pragma once
// シーン番号。ゲームを増やすときはここに追加し、SceneRegistration.cpp で生成関数を登録する。
// 起動シーンは Order.cpp の SceneManager::Initialize(...) で指定する（既定は GAME。GameScene はタイトル画面から始まる）。
enum SCENE { SAMPLE, TITLE, OPTION, ONODERA, NAGAI, SATOU, TSUBOKI, MIYAMOTO, GAME, RESULT, TUTORIAL };
