//! @file scene.cpp
//! @brief 各画面を管理するクラスの定義

//--------------------------------------------------------------------------------
// 
// OpenXOPS
// Copyright (c) 2014-2023, OpenXOPS Project / [-_-;](mikan) All rights reserved.
// 
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
// * Redistributions of source code must retain the above copyright notice, 
//   this list of conditions and the following disclaimer.
// * Redistributions in binary form must reproduce the above copyright notice, 
//   this list of conditions and the following disclaimer in the documentation 
//   and/or other materials provided with the distribution.
// * Neither the name of the OpenXOPS Project nor the names of its contributors 
//   may be used to endorse or promote products derived from this software 
//   without specific prior written permission.
// 
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
// ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL OpenXOPS Project BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//--------------------------------------------------------------------------------

#include "scene.h"

float SceneInterpAlpha = 1.0f;
bool SceneInterpValid = false;
extern class ObjectManager ObjMgr;

//! @brief UIスケーリング開始（MOD）
UIScaleScope::UIScaleScope(D3DGraphics *in_d3dg)
{
	d3dg = in_d3dg;
	active = false;
	float scale = GameConfig.GetUIScaleFactor();
	if( (scale != 1.0f)&&(d3dg != NULL)&&(d3dg->GetUIScale() == 1.0f) ){
		GameConfig.SetUIVirtualScale(scale);
		d3dg->SetUIScale(scale);
		active = true;
	}
}

//! @brief UIスケーリング終了（MOD）
UIScaleScope::~UIScaleScope()
{
	if( active == true ){
		GameConfig.SetUIVirtualScale(1.0f);
		d3dg->SetUIScale(1.0f);
	}
}

//! @brief 現在の拡大率を取得（MOD）
float UIScaleScope::GetScale()
{
	if( active == true ){ return d3dg->GetUIScale(); }
	return 1.0f;
}

//! @brief コンストラクタ
scene::scene()
{
	GameState = NULL;
	WindowCtrl = NULL; 
	d3dg = NULL;
	inputCtrl = NULL;
	framecnt = 0;
}

//! @brief ディストラクタ
scene::~scene()
{}

//! @brief クラスを設定
void scene::SetClass(StateMachine *in_GameState, WindowControl *in_WindowCtrl, D3DGraphics *in_d3dg, InputControl *in_inputCtrl)
{
	GameState = in_GameState;
	WindowCtrl = in_WindowCtrl; 
	d3dg = in_d3dg;
	inputCtrl = in_inputCtrl;
}

//! @brief シーン作成
int scene::Create()
{
	inputCtrl->MoveMouseCenter();
	framecnt = 0;

	GameState->NextState();
	return 0;
}

//! @brief シーン描画回復
int scene::Recovery()
{
	return 0;
}

//! @brief シーン入力処理
void scene::Input()
{
	inputCtrl->GetInputState(false);

	if( inputCtrl->CheckKeyDown(GetEscKeycode()) ){
		GameState->PushBackSpaceKey();
	}
	else if( inputCtrl->CheckMouseButtonUpL() ){
		GameState->PushMouseButton();
	}
}

//! @brief シーン計算処理
void scene::Process()
{
	framecnt += 1;
}

//! @brief シーン描画処理
//! @return 成功：false　失敗：true
//! @attention 失敗した場合、D3DGraphicsクラスのResetD3D()関数を呼び出してください。
bool scene::RenderMain()
{
	if( d3dg->StartRender() ){ return true; }

	d3dg->Draw2DBox(0, 0, GameConfig.GetScreenWidth(), GameConfig.GetScreenHeight(), d3dg->GetColorCode(0.0f,0.0f,0.0f,1.0f));
	d3dg->Draw2DTextureFontText(10, 10, "hello world !", d3dg->GetColorCode(1.0f,1.0f,1.0f,1.0f), 20, 32);

	d3dg->ScreenBrightness(GameConfig.GetScreenWidth(), GameConfig.GetScreenHeight(), GameConfig.GetBrightness());

	return d3dg->EndRender();
}

//! @brief 描画補間用の状態記録（MOD）
void scene::SaveInterpState()
{}

//! @brief シーン解放処理
void scene::Destroy()
{
	GameState->NextState();
}

//! @brief フレームカウントを元にアルファ値・透明度を設定（1回）
//! @param tframecnt 対象とするカウント値
//! @param MaxAlpha 最大アルファ値
//! @param timingsec 間隔・秒数
//! @param offsetsec オフセット・秒数
//! @param reversal 反転フラグ（false：フィールドイン　true：フィールドアウト）
//! @return アルファ値
float scene::GetEffectAlpha(unsigned int tframecnt, float MaxAlpha, float timingsec, float offsetsec, bool reversal)
{
	float alpha;
	unsigned int frametiming;
	unsigned int frameoffset;

	frametiming = (unsigned int)(timingsec*GAMEFPS);
	frameoffset = (unsigned int)(offsetsec*GAMEFPS);
	alpha = MaxAlpha/frametiming * (tframecnt - frameoffset);

	if( alpha < 0.0f ){ alpha = 0.0f; }
	if( alpha > 1.0f ){ alpha = 1.0f; }

	if( reversal == true ){
		return 1.0f - alpha;
	}
	return alpha;
}

//! @brief フレームカウントを元にアルファ値・透明度を設定（ループ）
//! @param tframecnt 対象とするカウント値
//! @param MaxAlpha 最大アルファ値
//! @param timingsec 間隔・秒数
//! @param reversal 反転フラグ（false：フィールドイン　true：フィールドアウト）
//! @return アルファ値
float scene::GetEffectAlphaLoop(unsigned int tframecnt, float MaxAlpha, float timingsec, bool reversal)
{
	float alpha;
	unsigned int frametiming;

	frametiming = (unsigned int)(timingsec*GAMEFPS);
	alpha = MaxAlpha/frametiming * (tframecnt%frametiming);

	if( reversal == true ){
		return 1.0f - alpha;
	}
	return alpha;
}

//! @brief コンストラクタ
D2Dscene::D2Dscene()
{
	gametitle = -1;
}

//! @brief ディストラクタ
D2Dscene::~D2Dscene()
{}

//! @brief 2Dシーン初期化
int D2Dscene::Create()
{
	gametitle = d3dg->LoadTexture("data\\title.dds", false, false);
	GameState->NextState();
	if( gametitle == -1 ){ return 1; }
	return 0;
}

//! @brief シーン描画回復
int D2Dscene::Recovery()
{
	//初期化
	gametitle = d3dg->LoadTexture("data\\title.dds", false, false);
	if( gametitle == -1 ){ return 1; }
	return 0;
}

//! @brief 2Dシーン描画処理（2D）
void D2Dscene::Render2D()
{
	d3dg->Draw2DTextureFontText(10, 10, "hello world !", d3dg->GetColorCode(1.0f,1.0f,1.0f,1.0f), 20, 32);
}

//! @brief 2Dシーン描画処理（メイン）
//! @return 成功：false　失敗：true
//! @attention 失敗した場合、D3DGraphicsクラスのResetD3D()関数を呼び出してください。
bool D2Dscene::RenderMain()
{
	if( d3dg->StartRender() ){ return true; }

	{
		UIScaleScope uiscale(d3dg);

		d3dg->Draw2DTexture(0, 0, gametitle, GameConfig.GetScreenWidth(), GameConfig.GetScreenHeight(), 0.4f);
		d3dg->Draw2DBox(11, 11, GameConfig.GetScreenWidth() - 10, GameConfig.GetScreenHeight() - 10, d3dg->GetColorCode(0.0f,0.0f,0.0f,0.75f));

		Render2D();
	}

	d3dg->ScreenBrightness(GameConfig.GetScreenWidth(), GameConfig.GetScreenHeight(), GameConfig.GetBrightness());

	return d3dg->EndRender();
}

//! @brief 2Dシーン解放
void D2Dscene::Destroy()
{
	d3dg->CleanupTexture(gametitle);
	GameState->NextState();
}


//! @brief コンストラクタ
D3Dscene::D3Dscene()
{
	GameSound = NULL;
	camera_x = 0.0f;
	camera_y = 0.0f;
	camera_z = 0.0f;
	camera_rx = 0.0f;
	camera_ry = 0.0f;
	for(int i=0; i<5; i++){ prev_camera[i] = 0.0f; render_camera_base[i] = 0.0f; }
}

//! @brief ディストラクタ
D3Dscene::~D3Dscene()
{}

//! @brief 3Dシーンクラスを設定
void D3Dscene::SetClass(StateMachine *in_GameState, WindowControl *in_WindowCtrl, D3DGraphics *in_d3dg, InputControl *in_inputCtrl, SoundManager *in_GameSound)
{
	GameState = in_GameState;
	WindowCtrl = in_WindowCtrl; 
	d3dg = in_d3dg;
	inputCtrl = in_inputCtrl;
	GameSound = in_GameSound;
}

//! @brief 3Dシーン主計算処理
void D3Dscene::Process()
{}

//! @brief 3Dシーンサウンド再生処理
void D3Dscene::Sound()
{
	//サウンドを再生
	GameSound->PlayWorldSound(camera_x, camera_y, camera_z, camera_rx, 1);
}

//! @brief 3Dシーン描画処理（3D）
void D3Dscene::Render3D()
{}

//! @brief 3Dシーン描画処理（2D）
void D3Dscene::Render2D()
{}

//! @brief 3Dシーン描画処理（メイン）
//! @return 成功：false　失敗：true
//! @attention 失敗した場合、D3DGraphicsクラスのResetD3D()関数を呼び出してください。
bool D3Dscene::RenderMain()
{
	//MOD: 描画補間（ロジック 33.3Hz の間を補間して描画する）
	float alpha = 1.0f;
	if( (GameConfig.GetMaxFPS() != -1)&&(SceneInterpValid == true) ){
		alpha = SceneInterpAlpha;
		if( alpha < 0.0f ){ alpha = 0.0f; }
		if( alpha > 1.0f ){ alpha = 1.0f; }
	}

	render_camera_base[0] = camera_x;
	render_camera_base[1] = camera_y;
	render_camera_base[2] = camera_z;
	render_camera_base[3] = camera_rx;
	render_camera_base[4] = camera_ry;

	if( alpha < 1.0f ){
		float dx = camera_x - prev_camera[0];
		float dy = camera_y - prev_camera[1];
		float dz = camera_z - prev_camera[2];
		if( dx*dx + dy*dy + dz*dz < 25.0f*25.0f ){
			camera_x = prev_camera[0] + dx*alpha;
			camera_y = prev_camera[1] + dy*alpha;
			camera_z = prev_camera[2] + dz*alpha;

			float drx = AngleNormalization(camera_rx - prev_camera[3]);
			float dry = AngleNormalization(camera_ry - prev_camera[4]);
			camera_rx = prev_camera[3] + drx*alpha;
			camera_ry = prev_camera[4] + dry*alpha;
		}
	}
	ObjMgr.IP_Apply(alpha);
	AdjustRenderCamera(alpha);

	//MOD: テスト用フレームログ（環境変数 XOPS_FRAMELOG=ファイル名）
	{
		static FILE *flog = NULL;
		static bool flog_init = false;
		if( flog_init == false ){
			flog_init = true;
			if( getenv("XOPS_FRAMELOG") != NULL ){ flog = fopen(getenv("XOPS_FRAMELOG"), "w"); }
		}
		if( flog != NULL ){
			LARGE_INTEGER f, c;
			QueryPerformanceFrequency(&f);
			QueryPerformanceCounter(&c);
			fprintf(flog, "%.3f %.4f %d %.4f %.4f %.4f %.5f %.5f\n", (double)c.QuadPart*1000.0/(double)f.QuadPart, alpha, (int)SceneInterpValid, camera_x, camera_y, camera_z, camera_rx, camera_ry);
		}
	}

	bool ret;
	if( d3dg->StartRender() ){
		ret = true;
	}
	else{
		Render3D();
		{
			UIScaleScope uiscale(d3dg);
			Render2D();
		}

		d3dg->ScreenBrightness(GameConfig.GetScreenWidth(), GameConfig.GetScreenHeight(), GameConfig.GetBrightness());

		ret = d3dg->EndRender();
	}

	//補間前の状態に戻す
	ObjMgr.IP_Restore();
	camera_x = render_camera_base[0];
	camera_y = render_camera_base[1];
	camera_z = render_camera_base[2];
	camera_rx = render_camera_base[3];
	camera_ry = render_camera_base[4];

	return ret;
}

//! @brief 描画直前のカメラ調整（MOD）
void D3Dscene::AdjustRenderCamera(float alpha)
{
	UNREFERENCED_PARAMETER(alpha);
}

//! @brief 描画補間用の状態記録（MOD）
void D3Dscene::SaveInterpState()
{
	prev_camera[0] = camera_x;
	prev_camera[1] = camera_y;
	prev_camera[2] = camera_z;
	prev_camera[3] = camera_rx;
	prev_camera[4] = camera_ry;
	ObjMgr.IP_Snapshot();
	SceneInterpValid = true;
}