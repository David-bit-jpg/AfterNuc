#pragma once

// 等距 2D 精灵基础库：公共定义。
// 视角固定为 2:1 等距（相机俯仰 -30°、偏航 45°），1 格 = 100 cm = 菱形宽 128 像素，即 1 像素 = 1.1049 cm。
// 精灵由 Tools/sprite_bake.py 烘焙、sprite_post.ps1 后处理、sprite_import.py 导入，清单在 Content/Sprites/sprites.txt。

#include "CoreMinimal.h"

class UTexture2D;
class UMaterialInterface;

namespace IsoSprite
{
	constexpr float CmPerPx = 1.10485435f;
	constexpr float CellCm = 100.f;
	const FVector ScreenRight(-0.70710678f, 0.70710678f, 0.f);
	const FVector ScreenUp(0.35355339f, 0.35355339f, 0.86602540f);
	const FVector ViewForward(0.61237244f, 0.61237244f, -0.5f);
	const FRotator ViewRotation(-30.f, 45.f, 0.f);

	/** 一张烘焙好的精灵：枢轴（落地点）像素坐标、尺寸、用于遮挡的代理盒（相对枢轴的世界坐标）。 */
	struct UE5GAME_API FSprite
	{
		int32 PivotX = 0, PivotY = 0, W = 1, H = 1;
		FVector BoundsMin = FVector(-20.f), BoundsMax = FVector(20.f);
		bool bHasBounds = false;
		UTexture2D* Texture = nullptr;
	};

	/** 按名字查精灵（如 "wall_brick_x_n_window"）；清单文件变动时自动重载。 */
	UE5GAME_API const FSprite* Find(FName Name);
	UE5GAME_API bool Exists(FName Name);
	UE5GAME_API void ReloadManifest();
	UE5GAME_API UMaterialInterface* SpriteMaterial();
	/** Translucent twin of M_Sprite (real partial transparency, e.g. see-through cut walls). */
	UE5GAME_API UMaterialInterface* SpriteMaterialTranslucent();
	UE5GAME_API UMaterialInterface* PostMaterial();

	/** 在屏幕平面内把世界点挪到最近的像素格上（深度不变），保证像素不抖。 */
	UE5GAME_API FVector SnapToPixel(const FVector& P);
	/** 精灵枢轴放在 Anchor 时，左上角纹素的屏幕坐标（cm）。材质用它做屏幕投影取样。 */
	UE5GAME_API FVector2D ScreenOrigin(const FSprite& S, const FVector& Anchor);
	/** 格子坐标（米，可带小数）-> 世界坐标。 */
	inline FVector CellToWorld(float X, float Y, float Z = 0.f) { return FVector(X * CellCm, Y * CellCm, Z); }
	/** 世界方向 -> 8 方向编号（0 = +X，逆时针每 45°）。 */
	UE5GAME_API int32 DirectionIndex8(const FVector& Dir);
}
