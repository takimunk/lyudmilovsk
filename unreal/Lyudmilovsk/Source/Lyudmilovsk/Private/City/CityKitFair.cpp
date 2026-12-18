// The weekend fair's kit (docs/weekend_fair.md): striped tents with their goods, the ticket booth, tin can alley, the wheel
// of luck, the hoopla, the long table, the barrel organ, the painted photo board, the garland poles and arches, and the two rides' parts (the chain swing's foot, crown and seat,
// the swing boats' frame and boat). Built in code like the rest of the kit (CityKit.h): metres, front +X, origin on the ground,
// colours in the vertex colour, glowing glass in UV2.x.
#include "CityKit.h"

// (named, not anonymous: unity builds put files of this folder together)
namespace LyudFairKit
{
	using namespace CityKit;

	FSkin Lamp(uint8 R, uint8 G, uint8 B)
	{
		FSkin S = Paint(R, G, B, 0.2f);
		S.Glow = 1.f;
		return S;
	}

	FSkin Canvas(uint8 R, uint8 G, uint8 B) { return Paint(R, G, B, 0.85f); }
	FSkin Cream() { return Paint(236, 228, 208, 0.85f); }
	FSkin Wood() { return Paint(138, 98, 62, 0.75f); }
	FSkin DarkWood() { return Paint(82, 56, 38, 0.75f); }
	FSkin Brass() { return Paint(204, 164, 72, 0.3f); }
	FSkin Steel() { return Paint(150, 152, 156, 0.35f); }

	/** A tent's own colour by its trade: apples red, floss pink, tea green, sweets yellow, balloons blue. */
	FSkin Trade(int32 V)
	{
		static const uint8 C[5][3] = { { 196, 44, 40 }, { 226, 120, 160 }, { 52, 128, 84 }, { 226, 168, 40 }, { 48, 104, 176 } };
		const int32 I = ((V % 5) + 5) % 5;
		return Canvas(C[I][0], C[I][1], C[I][2]);
	}

	/** One of the bulbs' four colours; at night it glows its own colour (UV2.y, M_CityProp), not the lamps' warm white. */
	FSkin Bulb(int32 V)
	{
		static const uint8 C[4][3] = { { 255, 214, 150 }, { 255, 120, 90 }, { 255, 226, 110 }, { 150, 220, 255 } };
		const int32 I = ((V % 4) + 4) % 4;
		FSkin S = Lamp(C[I][0], C[I][1], C[I][2]);
		S.GlowTint = 1.f;
		return S;
	}

	/** A striped roof over a rectangle: a ridge along Y at RidgeZ, eaves at EaveZ, the stripes running down the slopes. */
	void StripedRoof(FMesh& M, float HalfX, float HalfY, float EaveZ, float RidgeZ, const FSkin& A, const FSkin& B, int32 Stripes)
	{
		for (int32 S = 0; S < Stripes; S++)
		{
			const float Y0 = -HalfY + 2.f * HalfY * S / Stripes, Y1 = -HalfY + 2.f * HalfY * (S + 1) / Stripes;
			const FSkin& K = S % 2 ? A : B;
			M.Quad(FVector(HalfX, Y0, EaveZ), FVector(HalfX, Y1, EaveZ), FVector(0, Y1, RidgeZ), FVector(0, Y0, RidgeZ), K);
			M.Quad(FVector(0, Y0, RidgeZ), FVector(0, Y1, RidgeZ), FVector(-HalfX, Y1, EaveZ), FVector(-HalfX, Y0, EaveZ), K);
			// the same from underneath, darker (a tent is seen from inside too)
			FSkin D = K;
			D.Color *= 0.6f;
			M.Quad(FVector(0, Y0, RidgeZ - 0.01f), FVector(0, Y1, RidgeZ - 0.01f), FVector(HalfX, Y1, EaveZ - 0.01f), FVector(HalfX, Y0, EaveZ - 0.01f), D);
			M.Quad(FVector(-HalfX, Y0, EaveZ - 0.01f), FVector(-HalfX, Y1, EaveZ - 0.01f), FVector(0, Y1, RidgeZ - 0.01f), FVector(0, Y0, RidgeZ - 0.01f), D);
			// the scalloped valance along the front and the back
			M.Box(FVector(HalfX, (Y0 + Y1) * 0.5f, EaveZ - 0.11f), FVector(0.01f, (Y1 - Y0) * 0.5f, 0.11f), K, FRotator::ZeroRotator, true);
			M.Box(FVector(-HalfX, (Y0 + Y1) * 0.5f, EaveZ - 0.11f), FVector(0.01f, (Y1 - Y0) * 0.5f, 0.11f), K, FRotator::ZeroRotator, true);
		}
		// the gables
		for (float Y : { -HalfY, HalfY })
		{
			const int32 Vn = M.Pos.Num();
			const FVector N(0, Y > 0 ? 1 : -1, 0);
			M.Vert(FVector(-HalfX, Y, EaveZ), N, B);
			M.Vert(FVector(HalfX, Y, EaveZ), N, B);
			M.Vert(FVector(0, Y, RidgeZ), N, B);
			M.Tri(Vn, Vn + 1, Vn + 2, N);
			M.Tri(Vn, Vn + 2, Vn + 1, -N);
		}
	}

	/** A row of bulbs along Y at a height. */
	void BulbRow(FMesh& M, float X, float HalfY, float Z, int32 N, int32 First = 0)
	{
		for (int32 I = 0; I < N; I++)
		{
			M.Sphere(FVector(X, -HalfY + 2.f * HalfY * (I + 0.5f) / N, Z), 0.045f, 5, Bulb(First + I));
		}
	}

	/** A candy apple (or anything round on a stick) standing on its head: the stick up. */
	void OnStick(FMesh& M, const FVector& At, float R, const FSkin& K)
	{
		M.Sphere(At + FVector(0, 0, R), R, 6, K);
		M.Tube(At + FVector(0, 0, R * 1.8f), At + FVector(0, 0, R * 1.8f + 0.11f), 0.006f, 0.006f, 4, Paint(214, 190, 150, 0.8f), false, true);
	}

	/** A striped tent: four posts, a ridge roof, canvas walls behind and at the sides, a counter along the front. Faces +X.
	 *  V: 0 candy apples, 1 candy floss, 2 tea and doughnuts, 3 sweets and nuts, 4 balloons and pinwheels. */
	void Tent(FMesh& M, int32 V)
	{
		const FSkin A = Trade(V), B = Cream(), Post = DarkWood(), Top = Wood();
		const float Hx = 1.25f, Hy = 1.55f;
		for (float X : { -Hx, Hx }) for (float Y : { -Hy, Hy }) M.Bar(FVector(X, Y, 0), FVector(X, Y, 2.35f), 0.07f, 0.07f, Post);
		StripedRoof(M, Hx + 0.25f, Hy + 0.15f, 2.3f, 3.05f, A, B, 10);
		// the canvas: the back, and the sides to the counter
		for (int32 S = 0; S < 10; S++)
		{
			const float Y = -Hy + (S + 0.5f) * (2.f * Hy / 10);
			M.Box(FVector(-Hx, Y, 1.15f), FVector(0.012f, Hy / 10, 1.15f), S % 2 ? A : B, FRotator::ZeroRotator, true);
		}
		for (float Y : { -Hy, Hy })
		{
			for (int32 S = 0; S < 5; S++)
			{
				const float X = -Hx + (S + 0.5f) * (1.6f / 5);
				M.Box(FVector(X, Y, 1.15f), FVector(0.16f, 0.012f, 1.15f), S % 2 ? B : A, FRotator::ZeroRotator, true);
			}
		}
		// the counter (its top 0.98 m: the city thing <tag>_counter sits on it, tools/town/weekend_fair.py), a skirt in the trade's colour
		M.Box(FVector(0.75f, 0, 0.47f), FVector(0.3f, Hy - 0.05f, 0.47f), Top);
		M.Box(FVector(0.75f, 0, 0.96f), FVector(0.36f, Hy, 0.022f), Post);
		M.Box(FVector(1.06f, 0, 0.5f), FVector(0.012f, Hy - 0.05f, 0.42f), A, FRotator::ZeroRotator, true);
		BulbRow(M, Hx + 0.27f, Hy + 0.1f, 2.06f, 9, V);
		// a shelf behind the keeper
		M.Box(FVector(-Hx + 0.22f, 0, 0.9f), FVector(0.2f, Hy - 0.2f, 0.02f), Top);
		for (float Y : { -Hy + 0.25f, Hy - 0.25f }) M.Bar(FVector(-Hx + 0.22f, Y, 0), FVector(-Hx + 0.22f, Y, 0.9f), 0.05f, 0.05f, Post);
		FRandomStream R(V * 97 + 11);
		if (V == 0)
		{
			// candy apples in rows on a tray, a copper pan of caramel on a burner
			M.Box(FVector(0.75f, -0.55f, 1.0f), FVector(0.26f, 0.5f, 0.012f), Steel());
			for (int32 I = 0; I < 4; I++) for (int32 J = 0; J < 6; J++)
			{
				const bool bNut = (I + J) % 5 == 0;
				OnStick(M, FVector(0.56f + I * 0.125f, -0.98f + J * 0.17f, 1.01f), 0.046f, bNut ? Paint(150, 96, 48, 0.6f) : Paint(190, 20, 22, 0.15f));
			}
			TArray<FVector2D> Pan = { { 0.12, 1.06 }, { 0.2, 1.06 }, { 0.23, 1.2 }, { 0.215, 1.2 }, { 0.19, 1.09 } };
			M.Lathe(FVector(0.72f, 0.7f, 0), Pan, 14, [&](int32, int32) { return Paint(196, 118, 62, 0.3f); });
			M.Disc(FVector(0.72f, 0.7f, 1.17f), 0.f, 0.21f, 14, Paint(150, 30, 20, 0.1f));
			M.Box(FVector(0.72f, 0.7f, 1.02f), FVector(0.16f, 0.16f, 0.04f), Paint(40, 40, 44, 0.6f));
			for (int32 I = 0; I < 5; I++) M.Sphere(FVector(-Hx + 0.22f, -0.8f + I * 0.4f, 0.98f), 0.06f, 6, I % 2 ? Paint(170, 180, 60, 0.5f) : Paint(196, 60, 40, 0.5f));
		}
		else if (V == 1)
		{
			// the floss machine: a wide drum with a spinning head, clouds of floss on sticks along the counter
			TArray<FVector2D> Drum = { { 0.36, 1.0 }, { 0.42, 1.04 }, { 0.42, 1.22 }, { 0.4, 1.22 }, { 0.38, 1.06 }, { 0.0, 1.05 } };
			M.Lathe(FVector(0.72f, 0.55f, 0), Drum, 18, [&](int32, int32) { return Steel(); });
			M.Tube(FVector(0.72f, 0.55f, 1.05f), FVector(0.72f, 0.55f, 1.16f), 0.05f, 0.05f, 8, Brass(), false, true);
			for (int32 I = 0; I < 5; I++)
			{
				const FVector P(0.62f + (I % 2) * 0.2f, -1.2f + I * 0.3f, 1.0f);
				M.Tube(P, P + FVector(0, 0, 0.34f), 0.006f, 0.006f, 4, Paint(214, 190, 150, 0.8f), false, false);
				M.Sphere(P + FVector(0, 0, 0.42f), 0.13f, 7, I % 2 ? Paint(250, 190, 214, 0.95f) : Paint(246, 240, 236, 0.95f));
			}
			M.Box(FVector(-Hx + 0.22f, 0, 0.99f), FVector(0.14f, 0.3f, 0.07f), Paint(240, 236, 226, 0.8f));
		}
		else if (V == 2)
		{
			// a samovar with its pot on top, glasses in holders, a tray of doughnuts, stamped gingerbread
			TArray<FVector2D> Sam = { { 0.1, 1.0 }, { 0.13, 1.03 }, { 0.07, 1.08 }, { 0.16, 1.16 }, { 0.19, 1.34 }, { 0.16, 1.5 }, { 0.09, 1.54 }, { 0.06, 1.62 } };
			M.Lathe(FVector(0.72f, -0.75f, 0), Sam, 14, [&](int32, int32) { return Brass(); });
			M.Sphere(FVector(0.72f, -0.75f, 1.7f), 0.075f, 8, Paint(236, 232, 224, 0.4f));
			M.Tube(FVector(0.9f, -0.75f, 1.2f), FVector(0.98f, -0.75f, 1.18f), 0.014f, 0.01f, 6, Brass(), false, true);
			for (float Y : { -0.6f, -0.9f }) M.Bar(FVector(0.72f, Y - (Y > -0.75f ? -0.07f : 0.07f), 1.26f), FVector(0.72f, Y - (Y > -0.75f ? -0.07f : 0.07f), 1.42f), 0.015f, 0.015f, DarkWood());
			for (int32 I = 0; I < 5; I++) M.Tube(FVector(0.62f + (I % 2) * 0.16f, -0.3f + I * 0.13f, 1.0f), FVector(0.62f + (I % 2) * 0.16f, -0.3f + I * 0.13f, 1.09f), 0.03f, 0.034f, 8, Paint(150, 76, 30, 0.2f), false, true);
			M.Box(FVector(0.75f, 0.85f, 1.0f), FVector(0.24f, 0.36f, 0.012f), Steel());
			for (int32 I = 0; I < 3; I++) for (int32 J = 0; J < 4; J++) M.Sphere(FVector(0.6f + I * 0.15f, 0.6f + J * 0.17f, 1.04f), 0.055f, 6, Paint(214, 160, 90, 0.7f));
			for (int32 I = 0; I < 4; I++) M.Box(FVector(-Hx + 0.22f, -0.6f + I * 0.4f, 0.94f), FVector(0.07f, 0.09f, 0.012f), Paint(176, 112, 56, 0.7f));
		}
		else if (V == 3)
		{
			// jars of sweets, a stand of rooster lollipops, paper cones of sugared nuts
			for (int32 I = 0; I < 4; I++)
			{
				const FVector P(0.72f, -1.1f + I * 0.3f, 1.0f);
				M.Tube(P, P + FVector(0, 0, 0.24f), 0.09f, 0.09f, 10, Paint(224, 232, 232, 0.1f), false, true);
				M.Tube(P + FVector(0, 0, 0.01f), P + FVector(0, 0, 0.17f), 0.08f, 0.08f, 8, I % 2 ? Paint(214, 60, 50, 0.4f) : Paint(240, 196, 60, 0.4f), false, true);
				M.Tube(P + FVector(0, 0, 0.24f), P + FVector(0, 0, 0.27f), 0.07f, 0.07f, 8, Brass(), false, true);
			}
			M.Box(FVector(0.72f, 0.35f, 1.04f), FVector(0.1f, 0.3f, 0.04f), Wood());
			for (int32 I = 0; I < 8; I++)
			{
				const FVector P(0.68f + (I % 2) * 0.08f, 0.1f + I * 0.07f, 1.08f);
				M.Tube(P, P + FVector(0, 0, 0.14f), 0.005f, 0.005f, 4, Paint(214, 190, 150, 0.8f), false, false);
				M.Box(P + FVector(0, 0, 0.19f), FVector(0.008f, 0.04f, 0.05f), Paint(226, 70, 30, 0.15f), FRotator(0.f, R.FRandRange(-30.f, 30.f), 0.f), true);
			}
			for (int32 I = 0; I < 3; I++)
			{
				TArray<FVector2D> Cone = { { 0.005, 1.0 }, { 0.07, 1.2 } };
				M.Lathe(FVector(0.7f, 0.9f + I * 0.2f, 0), Cone, 8, [&](int32, int32) { return Paint(150, 118, 84, 0.9f); });
				M.Sphere(FVector(0.7f, 0.9f + I * 0.2f, 1.2f), 0.055f, 6, Paint(160, 104, 56, 0.5f));
			}
		}
		else
		{
			// balloons on strings from the corner post, pinwheels in a jar, paper lanterns hanging from the eave
			static const uint8 C[6][3] = { { 214, 40, 50 }, { 240, 196, 40 }, { 50, 120, 200 }, { 60, 160, 90 }, { 236, 120, 40 }, { 200, 90, 170 } };
			for (int32 I = 0; I < 9; I++)
			{
				const FVector Knot(Hx, Hy, 1.3f);
				const FVector P(Hx + R.FRandRange(-0.25f, 0.55f), Hy + R.FRandRange(-0.5f, 0.45f), 2.55f + R.FRandRange(0.f, 0.75f));
				M.Bar(Knot, P - FVector(0, 0, 0.17f), 0.006f, 0.006f, Paint(230, 230, 226, 0.8f));
				M.Sphere(P, 0.17f, 8, Paint(C[I % 6][0], C[I % 6][1], C[I % 6][2], 0.2f));
			}
			M.Tube(FVector(0.72f, -0.6f, 1.0f), FVector(0.72f, -0.6f, 1.2f), 0.09f, 0.1f, 10, Paint(60, 110, 150, 0.4f), false, false);
			for (int32 I = 0; I < 5; I++)
			{
				const FVector P(0.72f + R.FRandRange(-0.05f, 0.05f), -0.6f + R.FRandRange(-0.05f, 0.05f), 1.2f);
				const FVector T = P + FVector(R.FRandRange(-0.1f, 0.1f), R.FRandRange(-0.16f, 0.16f), 0.42f);
				M.Bar(P, T, 0.008f, 0.008f, Paint(214, 190, 150, 0.8f));
				for (int32 Bl = 0; Bl < 4; Bl++)
				{
					M.Box(T + FRotator(0.f, 0.f, 90.f * Bl).RotateVector(FVector(0.012f, 0.045f, 0.045f)), FVector(0.004f, 0.05f, 0.03f), Paint(C[(I + Bl) % 6][0], C[(I + Bl) % 6][1], C[(I + Bl) % 6][2], 0.6f),
						FRotator(0.f, 0.f, 90.f * Bl + 20.f), true);
				}
			}
			for (int32 I = 0; I < 4; I++)
			{
				const FVector P(Hx + 0.18f, -1.0f + I * 0.55f, 1.78f);
				M.Bar(P + FVector(0, 0, 0.11f), FVector(P.X, P.Y, 2.2f), 0.005f, 0.005f, Steel());
				M.Sphere(P, 0.11f, 8, Lamp(255, 196, 96));
			}
		}
		M.Collide(FVector(0.75f, 0, 0.5f), FVector(0.36f, Hy, 0.5f));
		M.Collide(FVector(-Hx, 0, 1.15f), FVector(0.06f, Hy, 1.15f));
		for (float Y : { -Hy, Hy }) M.Collide(FVector(-0.45f, Y, 1.15f), FVector(0.8f, 0.06f, 1.15f));
	}

	/** The ticket booth: a little painted cabin with a window and a sill (the city thing cash_window at 1.05 m). Faces +X. */
	void CashBooth(FMesh& M)
	{
		const FSkin Wall = Paint(214, 72, 56, 0.7f), Trim = Cream(), Roof = Paint(52, 96, 140, 0.6f);
		const float H = 0.8f;
		M.Box(FVector(-H, 0, 1.15f), FVector(0.03f, H, 1.15f), Wall);
		for (float Y : { -H, H }) M.Box(FVector(0, Y, 1.15f), FVector(H, 0.03f, 1.15f), Wall);
		M.Box(FVector(H, 0, 0.5f), FVector(0.03f, H, 0.5f), Wall);
		M.Box(FVector(H, 0, 2.05f), FVector(0.03f, H, 0.25f), Wall);
		for (float Y : { -H + 0.12f, H - 0.12f }) M.Box(FVector(H, Y, 1.4f), FVector(0.03f, 0.12f, 0.4f), Wall);
		M.Box(FVector(H + 0.1f, 0, 1.02f), FVector(0.16f, 0.6f, 0.02f), DarkWood());
		for (float Y : { -0.58f, 0.58f }) M.Box(FVector(H + 0.035f, Y, 1.4f), FVector(0.012f, 0.03f, 0.4f), Trim);
		M.Box(FVector(H + 0.035f, 0, 1.8f), FVector(0.012f, 0.6f, 0.03f), Trim);
		TArray<FVector2D> Top = { { 1.25, 2.3 }, { 1.25, 2.38 }, { 0.0, 3.0 } };
		M.Lathe(FVector::ZeroVector, Top, 4, [&](int32 K, int32 S) { return K == 0 ? Trim : (S % 2 ? Roof : Paint(64, 112, 160, 0.6f)); }, PI / 4, PI / 4 + 2 * PI);
		M.Sphere(FVector(0, 0, 3.05f), 0.08f, 8, Brass());
		// the sign over the window: a board with bulbs round it
		M.Box(FVector(H + 0.05f, 0, 2.1f), FVector(0.02f, 0.62f, 0.16f), Paint(246, 220, 120, 0.6f));
		BulbRow(M, H + 0.09f, 0.62f, 2.3f, 6, 1);
		BulbRow(M, H + 0.09f, 0.62f, 1.9f, 6, 3);
		// a roll of tickets on the sill
		M.Tube(FVector(H + 0.1f, 0.35f, 1.04f), FVector(H + 0.1f, 0.35f, 1.08f), 0.05f, 0.05f, 10, Paint(236, 150, 164, 0.8f), false, true);
		M.Collide(FVector(0.05f, 0, 1.15f), FVector(H + 0.2f, H, 1.15f));
	}

	/** The fair's poster on two legs (the city thing wfair_poster at 1.5 m). Faces +X. */
	void Poster(FMesh& M)
	{
		for (float Y : { -0.55f, 0.55f }) M.Bar(FVector(0, Y, 0), FVector(0, Y, 2.05f), 0.06f, 0.06f, DarkWood());
		M.Box(FVector(0, 0, 1.45f), FVector(0.025f, 0.62f, 0.55f), Wood());
		M.Box(FVector(0.03f, 0, 1.5f), FVector(0.004f, 0.5f, 0.42f), Paint(244, 232, 196, 0.9f));
		M.Box(FVector(0.035f, 0, 1.78f), FVector(0.004f, 0.4f, 0.07f), Paint(196, 44, 40, 0.8f));
		for (int32 I = 0; I < 4; I++) M.Box(FVector(0.035f, 0, 1.6f - I * 0.11f), FVector(0.004f, 0.36f - 0.05f * (I % 2), 0.018f), Paint(60, 60, 70, 0.8f));
		M.Box(FVector(0.035f, -0.25f, 1.17f), FVector(0.004f, 0.14f, 0.08f), Paint(52, 96, 140, 0.8f));
		M.Box(FVector(0, 0, 2.06f), FVector(0.12f, 0.72f, 0.02f), DarkWood(), FRotator(0.f, 0.f, 0.f), true);
		M.Collide(FVector(0, 0, 1.0f), FVector(0.08f, 0.65f, 1.0f));
	}

	/** Tin can alley: a deep booth with pyramids of cans on a shelf at the back, a counter with rag balls in front. Faces +X. */
	void CansBooth(FMesh& M)
	{
		const FSkin A = Paint(52, 96, 140, 0.85f), B = Cream(), Post = DarkWood();
		const float Hx = 1.1f, Hy = 1.5f;
		for (float X : { -Hx, Hx }) for (float Y : { -Hy, Hy }) M.Bar(FVector(X, Y, 0), FVector(X, Y, 2.35f), 0.07f, 0.07f, Post);
		StripedRoof(M, Hx + 0.2f, Hy + 0.12f, 2.3f, 2.9f, A, B, 10);
		M.Box(FVector(-Hx, 0, 1.15f), FVector(0.012f, Hy, 1.15f), Paint(40, 60, 90, 0.9f), FRotator::ZeroRotator, true);
		for (float Y : { -Hy, Hy }) M.Box(FVector(-0.2f, Y, 1.15f), FVector(Hx - 0.2f, 0.012f, 1.15f), A, FRotator::ZeroRotator, true);
		// the counter (the thing cans_shelf at 1.0 m), three rag balls in a box
		M.Box(FVector(0.95f, 0, 0.48f), FVector(0.16f, Hy - 0.05f, 0.48f), Wood());
		M.Box(FVector(0.95f, 0, 0.975f), FVector(0.22f, Hy, 0.02f), Post);
		for (int32 I = 0; I < 3; I++) M.Sphere(FVector(0.95f, -0.25f + I * 0.14f, 1.045f), 0.05f, 6, Paint(200, 190, 170, 0.95f));
		// the shelf and the pyramids: three, two, one
		M.Box(FVector(-Hx + 0.3f, 0, 1.1f), FVector(0.22f, Hy - 0.15f, 0.02f), Wood());
		for (float Y : { -Hy + 0.3f, Hy - 0.3f }) M.Bar(FVector(-Hx + 0.3f, Y, 0), FVector(-Hx + 0.3f, Y, 1.1f), 0.05f, 0.05f, Post);
		static const uint8 C[3][3] = { { 196, 60, 50 }, { 220, 186, 70 }, { 70, 130, 110 } };
		for (int32 Py = 0; Py < 3; Py++)
		{
			const float Cy = -0.85f + Py * 0.85f;
			int32 N = 0;
			for (int32 Row = 0; Row < 3; Row++) for (int32 I = 0; I < 3 - Row; I++, N++)
			{
				const FVector P(-Hx + 0.3f, Cy + (I - (2 - Row) * 0.5f) * 0.105f, 1.12f + Row * 0.125f);
				M.Tube(P, P + FVector(0, 0, 0.12f), 0.048f, 0.048f, 8, Paint(C[(N + Py) % 3][0], C[(N + Py) % 3][1], C[(N + Py) % 3][2], 0.35f), false, true);
			}
		}
		// prizes hanging under the eave: rooster lollipops' paper flags
		for (int32 I = 0; I < 7; I++) M.Box(FVector(Hx + 0.1f, -1.2f + I * 0.4f, 2.0f), FVector(0.006f, 0.07f, 0.09f), I % 2 ? Paint(226, 70, 30, 0.6f) : Paint(240, 196, 40, 0.6f));
		BulbRow(M, Hx + 0.22f, Hy + 0.05f, 2.08f, 8, 2);
		M.Collide(FVector(0.95f, 0, 0.5f), FVector(0.22f, Hy, 0.5f));
		M.Collide(FVector(-Hx, 0, 1.15f), FVector(0.06f, Hy, 1.15f));
		for (float Y : { -Hy, Hy }) M.Collide(FVector(-0.2f, Y, 1.15f), FVector(Hx - 0.2f, 0.06f, 1.15f));
	}

	/** The wheel of luck: an upright painted wheel on a post behind a little table (the thing luck_wheel at 1.3 m). Faces +X. */
	void LuckBooth(FMesh& M)
	{
		const FSkin Post = DarkWood();
		M.Bar(FVector(-0.1f, 0, 0), FVector(-0.1f, 0, 2.5f), 0.1f, 0.1f, Post);
		M.Box(FVector(-0.1f, 0, 0.04f), FVector(0.4f, 0.4f, 0.04f), Post);
		static const uint8 C[6][3] = { { 196, 44, 40 }, { 240, 196, 40 }, { 52, 96, 140 }, { 236, 228, 208 }, { 52, 128, 84 }, { 226, 120, 40 } };
		const FVector Hub(0.0f, 0, 1.75f);
		const int32 N = 12;
		for (int32 I = 0; I < N; I++)
		{
			const float A0 = 2 * PI * I / N, A1 = 2 * PI * (I + 1) / N;
			const FSkin K = Paint(C[I % 6][0], C[I % 6][1], C[I % 6][2], 0.5f);
			const int32 Vn = M.Pos.Num();
			const FVector Nrm(1, 0, 0);
			M.Vert(Hub, Nrm, K);
			M.Vert(Hub + FVector(0, FMath::Cos(A0) * 0.7f, FMath::Sin(A0) * 0.7f), Nrm, K);
			M.Vert(Hub + FVector(0, FMath::Cos(A1) * 0.7f, FMath::Sin(A1) * 0.7f), Nrm, K);
			M.Tri(Vn, Vn + 1, Vn + 2, Nrm);
			// the pegs the pointer clicks over, a bulb on every second
			const FVector Peg = Hub + FVector(0.02f, FMath::Cos(A0) * 0.66f, FMath::Sin(A0) * 0.66f);
			if (I % 2) M.Sphere(Peg, 0.035f, 5, Bulb(I / 2));
			else M.Tube(Peg - FVector(0.02f, 0, 0), Peg + FVector(0.03f, 0, 0), 0.01f, 0.01f, 4, Brass(), false, true);
		}
		M.Tube(Hub - FVector(0.06f, 0, 0), Hub - FVector(0.001f, 0, 0), 0.72f, 0.72f, 24, Post, true, false);
		M.Sphere(Hub + FVector(0.03f, 0, 0), 0.06f, 8, Brass());
		// the star at the top sector, the pointer over it
		M.Sphere(Hub + FVector(0.02f, 0, 0.45f), 0.06f, 5, Lamp(255, 230, 120));
		M.Bar(FVector(0.03f, 0, 2.55f), FVector(0.03f, 0, 2.38f), 0.03f, 0.03f, Paint(196, 44, 40, 0.4f));
		// the table with the box of sweets
		M.Box(FVector(0.8f, 0, 0.74f), FVector(0.3f, 0.5f, 0.02f), Wood());
		for (float X : { 0.56f, 1.04f }) for (float Y : { -0.42f, 0.42f }) M.Bar(FVector(X, Y, 0), FVector(X, Y, 0.74f), 0.04f, 0.04f, Post);
		M.Box(FVector(0.8f, 0.2f, 0.8f), FVector(0.12f, 0.16f, 0.04f), Paint(196, 44, 40, 0.6f));
		// an umbrella over it all
		M.Tube(FVector(0.75f, -0.55f, 0), FVector(0.75f, -0.55f, 2.6f), 0.025f, 0.025f, 6, Steel(), false, false);
		TArray<FVector2D> Um = { { 1.3, 2.4 }, { 0.0, 2.75 } };
		M.Lathe(FVector(0.75f, -0.55f, 0), Um, 10, [&](int32, int32 S) { return S % 2 ? Paint(240, 196, 40, 0.85f) : Paint(196, 44, 40, 0.85f); });
		TArray<FVector2D> UmIn = { { 0.0, 2.74 }, { 1.29, 2.39 } };
		M.Lathe(FVector(0.75f, -0.55f, 0), UmIn, 10, [&](int32, int32 S) { FSkin K = S % 2 ? Paint(240, 196, 40, 0.85f) : Paint(196, 44, 40, 0.85f); K.Color *= 0.6f; return K; });
		M.Collide(FVector(-0.1f, 0, 1.25f), FVector(0.12f, 0.72f, 1.25f));
		M.Collide(FVector(0.8f, 0, 0.4f), FVector(0.3f, 0.5f, 0.4f));
	}

	/** The hoopla: a striped booth open at the front, a counter with a peg of wooden rings, behind it three steps of bottles
	 *  (rings already on a few necks) and pinwheels on nails for prizes (the thing rings_counter at 0.98 m). Faces +X. */
	void RingsBooth(FMesh& M)
	{
		const FSkin A = Paint(52, 128, 84, 0.85f), B = Cream(), Post = DarkWood();
		const float Hx = 1.1f, Hy = 1.5f;
		for (float X : { -Hx, Hx }) for (float Y : { -Hy, Hy }) M.Bar(FVector(X, Y, 0), FVector(X, Y, 2.35f), 0.07f, 0.07f, Post);
		StripedRoof(M, Hx + 0.2f, Hy + 0.12f, 2.3f, 2.9f, A, B, 10);
		M.Box(FVector(-Hx, 0, 1.15f), FVector(0.012f, Hy, 1.15f), Paint(36, 80, 56, 0.9f), FRotator::ZeroRotator, true);
		// the sides only behind the keeper's corner (+Y at the front stays open: tools/town/weekend_fair.py puts the barker there)
		for (float Y : { -Hy, Hy }) M.Box(FVector(-0.5f, Y, 1.15f), FVector(0.6f, 0.012f, 1.15f), A, FRotator::ZeroRotator, true);
		// the counter, a peg with a stack of rings on it
		M.Box(FVector(0.95f, 0, 0.47f), FVector(0.16f, Hy - 0.05f, 0.47f), Wood());
		M.Box(FVector(0.95f, 0, 0.96f), FVector(0.22f, Hy, 0.02f), Post);
		M.Box(FVector(1.12f, 0, 0.5f), FVector(0.012f, Hy - 0.05f, 0.4f), A, FRotator::ZeroRotator, true);
		static const uint8 RC[4][3] = { { 196, 44, 40 }, { 240, 196, 40 }, { 52, 96, 140 }, { 236, 228, 208 } };
		M.Tube(FVector(0.95f, -0.9f, 0.98f), FVector(0.95f, -0.9f, 1.2f), 0.012f, 0.012f, 4, Post, false, true);
		for (int32 I = 0; I < 6; I++)
		{
			M.Disc(FVector(0.95f, -0.9f, 0.99f + I * 0.018f), 0.03f, 0.075f, 10, Paint(RC[I % 4][0], RC[I % 4][1], RC[I % 4][2], 0.6f));
		}
		// the steps and the bottles: five, five and four, the far rows higher
		for (int32 Row = 0; Row < 3; Row++)
		{
			const float X = -0.15f - Row * 0.3f, Top = 0.55f + Row * 0.25f;
			M.Box(FVector(X, 0, Top - 0.02f), FVector(0.14f, Hy - 0.2f, 0.02f), Wood());
			M.Box(FVector(X + 0.135f, 0, Top * 0.5f), FVector(0.005f, Hy - 0.2f, Top * 0.5f - 0.02f), Paint(36, 80, 56, 0.9f));
			const int32 N = Row == 2 ? 4 : 5;
			for (int32 I = 0; I < N; I++)
			{
				const float Y = (I - (N - 1) * 0.5f) * 0.42f;
				const FSkin Glass = (I + Row) % 3 == 0 ? Paint(60, 120, 70, 0.15f) : ((I + Row) % 3 == 1 ? Paint(130, 80, 40, 0.15f) : Paint(170, 200, 190, 0.1f));
				TArray<FVector2D> Bottle = { { 0.045, Top }, { 0.045, Top + 0.17 }, { 0.016, Top + 0.24 }, { 0.016, Top + 0.3 } };
				M.Lathe(FVector(X, Y, 0), Bottle, 8, [&](int32, int32) { return Glass; });
				if ((I * 3 + Row) % 4 == 1)
				{
					M.Disc(FVector(X, Y, Top + 0.2f), 0.025f, 0.075f, 10, Paint(RC[(I + Row) % 4][0], RC[(I + Row) % 4][1], RC[(I + Row) % 4][2], 0.6f));
				}
			}
		}
		// the prizes: pinwheels on nails along the back wall, a few rings dropped on the floor
		for (int32 I = 0; I < 6; I++)
		{
			const FVector P(-Hx + 0.03f, -1.15f + I * 0.46f, 1.85f);
			for (int32 Bl = 0; Bl < 4; Bl++)
			{
				M.Box(P + FRotator(0.f, 0.f, 90.f * Bl).RotateVector(FVector(0.012f, 0.045f, 0.045f)), FVector(0.004f, 0.05f, 0.03f),
					Paint(RC[(I + Bl) % 4][0], RC[(I + Bl) % 4][1], RC[(I + Bl) % 4][2], 0.6f), FRotator(0.f, 0.f, 90.f * Bl + 20.f), true);
			}
		}
		for (int32 I = 0; I < 3; I++) M.Disc(FVector(0.3f - I * 0.2f, -0.6f + I * 0.5f, 0.01f), 0.03f, 0.075f, 10, Paint(RC[I][0], RC[I][1], RC[I][2], 0.7f));
		BulbRow(M, Hx + 0.22f, Hy + 0.05f, 2.08f, 8, 1);
		M.Collide(FVector(0.95f, 0, 0.5f), FVector(0.22f, Hy, 0.5f));
		M.Collide(FVector(-Hx, 0, 1.15f), FVector(0.06f, Hy, 1.15f));
		for (float Y : { -Hy, Hy }) M.Collide(FVector(-0.5f, Y, 1.15f), FVector(0.6f, 0.06f, 1.15f));
	}

	/** A long trestle table with a bench on each side (the things table_town and table_sea sit at +-0.62 m, 0.45 m up), a
	 *  checked oilcloth, two glasses and a paper cone left on it. The table runs along Y; faces +X. */
	void BenchTable(FMesh& M)
	{
		const FSkin Top = Wood(), Leg = DarkWood(), Cloth = Paint(196, 60, 52, 0.8f), Cloth2 = Paint(236, 228, 208, 0.8f);
		const float Hy = 1.0f;
		M.Box(FVector(0, 0, 0.74f), FVector(0.4f, Hy, 0.025f), Top);
		// the oilcloth: a check of two colours
		for (int32 I = 0; I < 4; I++) for (int32 J = 0; J < 8; J++)
		{
			M.Box(FVector(-0.3f + I * 0.2f, -0.875f + J * 0.25f, 0.767f), FVector(0.1f, 0.125f, 0.002f), (I + J) % 2 ? Cloth : Cloth2, FRotator::ZeroRotator, false);
		}
		for (float Y : { -Hy + 0.15f, Hy - 0.15f })
		{
			M.Bar(FVector(-0.3f, Y, 0), FVector(0.f, Y, 0.72f), 0.05f, 0.05f, Leg);
			M.Bar(FVector(0.3f, Y, 0), FVector(0.f, Y, 0.72f), 0.05f, 0.05f, Leg);
		}
		M.Bar(FVector(0, -Hy + 0.15f, 0.3f), FVector(0, Hy - 0.15f, 0.3f), 0.04f, 0.04f, Leg);
		// the benches
		for (float X : { -0.62f, 0.62f })
		{
			M.Box(FVector(X, 0, 0.43f), FVector(0.14f, Hy, 0.02f), Top, FRotator::ZeroRotator, true);
			for (float Y : { -Hy + 0.12f, Hy - 0.12f }) M.Box(FVector(X, Y, 0.205f), FVector(0.1f, 0.03f, 0.205f), Leg);
		}
		// a tea glass in its holder, an empty glass, a paper cone of nuts
		M.Tube(FVector(0.15f, -0.5f, 0.77f), FVector(0.15f, -0.5f, 0.86f), 0.03f, 0.034f, 8, Brass(), false, true);
		M.Tube(FVector(-0.2f, 0.3f, 0.77f), FVector(-0.2f, 0.3f, 0.86f), 0.03f, 0.034f, 8, Paint(224, 232, 232, 0.1f), false, true);
		M.Bar(FVector(0.1f, 0.55f, 0.79f), FVector(-0.05f, 0.62f, 0.79f), 0.05f, 0.05f, Paint(150, 118, 84, 0.9f));
		M.Collide(FVector(0, 0, 0.38f), FVector(0.4f, Hy, 0.38f));
	}

	/** The barrel organ on its cart: a painted box with a row of pipes, a crank, two spoked wheels, a hat for coins. Faces +X. */
	void Organ(FMesh& M)
	{
		const FSkin Box = Paint(150, 40, 44, 0.5f), Gold = Brass(), Dark = DarkWood();
		// the cart
		M.Box(FVector(0, 0, 0.66f), FVector(0.4f, 0.62f, 0.03f), Dark);
		for (float Y : { -0.66f, 0.66f })
		{
			for (int32 I = 0; I < 16; I++)
			{
				const float A0 = 2 * PI * I / 16, A1 = 2 * PI * (I + 1) / 16;
				M.Bar(FVector(FMath::Cos(A0) * 0.32f, Y, 0.34f + FMath::Sin(A0) * 0.32f), FVector(FMath::Cos(A1) * 0.32f, Y, 0.34f + FMath::Sin(A1) * 0.32f), 0.04f, 0.035f, Dark);
			}
			for (int32 I = 0; I < 8; I++)
			{
				const float A = 2 * PI * I / 8;
				M.Bar(FVector(0, Y, 0.34f), FVector(FMath::Cos(A) * 0.31f, Y, 0.34f + FMath::Sin(A) * 0.31f), 0.02f, 0.02f, Gold);
			}
		}
		M.Bar(FVector(0, -0.66f, 0.34f), FVector(0, 0.66f, 0.34f), 0.04f, 0.04f, Dark);
		for (float Y : { -0.4f, 0.4f }) M.Bar(FVector(-0.4f, Y, 0.66f), FVector(-1.1f, Y, 0.95f), 0.035f, 0.035f, Dark);
		M.Bar(FVector(0.36f, 0, 0.66f), FVector(0.36f, 0, 0.0f), 0.04f, 0.04f, Dark);
		// the box: a carved front with a painted panel, the pipes on top (the thing organ_box at 1.0 m in front)
		M.Box(FVector(0, 0, 1.0f), FVector(0.3f, 0.5f, 0.31f), Box);
		M.Box(FVector(0.305f, 0, 1.0f), FVector(0.006f, 0.4f, 0.22f), Paint(236, 220, 170, 0.6f));
		M.Box(FVector(0.312f, 0, 1.0f), FVector(0.004f, 0.3f, 0.14f), Paint(60, 120, 150, 0.6f));
		M.Sphere(FVector(0.32f, 0.12f, 1.05f), 0.05f, 6, Lamp(255, 220, 130));
		for (float Z : { 0.7f, 1.3f }) M.Box(FVector(0, 0, Z), FVector(0.33f, 0.53f, 0.02f), Gold);
		for (int32 I = 0; I < 9; I++)
		{
			const float Y = -0.4f + I * 0.1f, H = 0.22f + 0.2f * (1.f - FMath::Abs(I - 4) / 4.f);
			M.Tube(FVector(0.12f, Y, 1.32f), FVector(0.12f, Y, 1.32f + H), 0.03f, 0.03f, 8, Gold, false, true);
		}
		// the crank on the grinder's side (+Y)
		M.Tube(FVector(0, 0.5f, 1.02f), FVector(0, 0.62f, 1.02f), 0.015f, 0.015f, 6, Steel(), false, false);
		M.Bar(FVector(0, 0.62f, 1.02f), FVector(0.12f, 0.62f, 0.92f), 0.018f, 0.018f, Steel());
		M.Tube(FVector(0.12f, 0.62f, 0.92f), FVector(0.12f, 0.74f, 0.92f), 0.018f, 0.018f, 6, Dark, false, true);
		// the hat for coins on a stool
		M.Tube(FVector(0.75f, -0.5f, 0), FVector(0.75f, -0.5f, 0.42f), 0.16f, 0.14f, 10, Wood(), false, true);
		TArray<FVector2D> Hat = { { 0.15, 0.42 }, { 0.15, 0.44 }, { 0.09, 0.44 }, { 0.08, 0.53 }, { 0.07, 0.53 }, { 0.07, 0.45 } };
		M.Lathe(FVector(0.75f, -0.5f, 0), Hat, 12, [&](int32, int32) { return Paint(50, 46, 44, 0.9f); });
		M.Collide(FVector(0, 0, 0.7f), FVector(0.42f, 0.7f, 0.7f));
	}

	/** A ride keeper's post: a stand with a lever and a bell under a small round canopy. Faces +X. V: the canopy's colours. */
	void RideHut(FMesh& M, int32 V)
	{
		const FSkin A = V % 2 ? Paint(52, 96, 140, 0.85f) : Paint(196, 44, 40, 0.85f), B = Cream();
		M.Tube(FVector(-0.45f, 0, 0), FVector(-0.45f, 0, 2.45f), 0.035f, 0.035f, 8, Steel(), false, false);
		TArray<FVector2D> Um = { { 1.1, 2.2 }, { 0.0, 2.55 } };
		M.Lathe(FVector(-0.45f, 0, 0), Um, 12, [&](int32, int32 S) { return S % 2 ? A : B; });
		TArray<FVector2D> UmIn = { { 0.0, 2.54 }, { 1.09, 2.19 } };
		M.Lathe(FVector(-0.45f, 0, 0), UmIn, 12, [&](int32, int32 S) { FSkin K = S % 2 ? A : B; K.Color *= 0.6f; return K; });
		M.Box(FVector(0.2f, 0, 0.5f), FVector(0.22f, 0.3f, 0.5f), Paint(70, 76, 84, 0.6f));
		M.Box(FVector(0.2f, 0, 1.02f), FVector(0.26f, 0.34f, 0.02f), DarkWood());
		M.Bar(FVector(0.2f, -0.15f, 1.04f), FVector(0.3f, -0.15f, 1.4f), 0.025f, 0.025f, Steel());
		M.Sphere(FVector(0.3f, -0.15f, 1.43f), 0.045f, 6, Paint(196, 44, 40, 0.3f));
		M.Sphere(FVector(0.2f, 0.16f, 1.1f), 0.05f, 6, Lamp(120, 255, 140));
		TArray<FVector2D> Bell = { { 0.09, 1.86 }, { 0.07, 1.94 }, { 0.02, 2.0 } };
		M.Lathe(FVector(-0.2f, 0.3f, 0), Bell, 10, [&](int32, int32) { return Brass(); });
		M.Bar(FVector(-0.45f, 0, 2.02f), FVector(-0.2f, 0.3f, 2.02f), 0.015f, 0.015f, Steel());
		M.Collide(FVector(0.2f, 0, 0.5f), FVector(0.24f, 0.32f, 0.5f));
	}

	/** A garland pole: a slim painted mast on a weighted foot, a lamp ball on top. */
	void Pole(FMesh& M)
	{
		M.Box(FVector(0, 0, 0.09f), FVector(0.22f, 0.22f, 0.09f), Paint(70, 76, 84, 0.7f));
		for (int32 S = 0; S < 8; S++)
		{
			M.Tube(FVector(0, 0, 0.18f + S * 0.53f), FVector(0, 0, 0.18f + (S + 1) * 0.53f), 0.04f, 0.04f, 8, S % 2 ? Paint(196, 44, 40, 0.5f) : Cream(), false, false);
		}
		M.Sphere(FVector(0, 0, 4.5f), 0.09f, 8, Lamp(255, 220, 150));
		M.Collide(FVector(0, 0, 1.2f), FVector(0.09f, 0.09f, 1.2f));
	}

	/** The fair's arch over the lane: two masts 7 m apart along Y, a painted beam with pennants and bulbs. The lane runs along X. */
	void Arch(FMesh& M)
	{
		const float Hy = 3.5f, H = 4.6f;
		for (float Y : { -Hy, Hy })
		{
			M.Box(FVector(0, Y, 0.12f), FVector(0.28f, 0.28f, 0.12f), Paint(70, 76, 84, 0.7f));
			for (int32 S = 0; S < 8; S++) M.Tube(FVector(0, Y, 0.24f + S * 0.56f), FVector(0, Y, 0.24f + (S + 1) * 0.56f), 0.07f, 0.07f, 8, S % 2 ? Cream() : Paint(52, 96, 140, 0.5f), false, false);
			M.Sphere(FVector(0, Y, H + 0.25f), 0.12f, 8, Lamp(255, 220, 150));
			M.Collide(FVector(0, Y, 1.2f), FVector(0.12f, 0.12f, 1.2f));
		}
		// the beam: an arc of boards, yellow with a red edge
		const int32 N = 14;
		for (int32 I = 0; I < N; I++)
		{
			const float T0 = float(I) / N, T1 = float(I + 1) / N;
			const FVector P0(0, -Hy + 2 * Hy * T0, H - 0.5f + 1.1f * FMath::Sin(PI * T0)), P1(0, -Hy + 2 * Hy * T1, H - 0.5f + 1.1f * FMath::Sin(PI * T1));
			M.Bar(P0, P1, 0.05f, 0.5f, Paint(240, 200, 70, 0.6f));
			M.Bar(P0 + FVector(0, 0, 0.28f), P1 + FVector(0, 0, 0.28f), 0.07f, 0.06f, Paint(196, 44, 40, 0.5f));
			for (float X : { -0.05f, 0.05f }) M.Sphere((P0 + P1) * 0.5f + FVector(X, 0, 0.36f), 0.05f, 5, Bulb(I));
			// a pennant under every board
			static const uint8 C[4][3] = { { 196, 44, 40 }, { 52, 96, 140 }, { 52, 128, 84 }, { 236, 228, 208 } };
			const FSkin K = Paint(C[I % 4][0], C[I % 4][1], C[I % 4][2], 0.8f);
			const FVector Mid = (P0 + P1) * 0.5f - FVector(0, 0, 0.27f);
			for (float Side : { 1.f, -1.f })
			{
				const int32 Vn = M.Pos.Num();
				const FVector Nrm(Side, 0, 0);
				M.Vert(Mid + FVector(0, -0.2f, 0), Nrm, K);
				M.Vert(Mid + FVector(0, 0.2f, 0), Nrm, K);
				M.Vert(Mid + FVector(0, 0, -0.4f), Nrm, K);
				M.Tri(Vn, Vn + 1, Vn + 2, Nrm);
			}
		}
	}

	/** The face-in-hole photo board's holes (tools/town/weekend_fair.py PHOTO_HOLES, the pose spots stand behind them): their
	 *  middles along Y, their height, half width and half height, metres. */
	constexpr float BoardHoleY = 0.45f, BoardHoleZ = 1.62f, BoardHoleRy = 0.11f, BoardHoleRz = 0.14f;

	/** One cell of the board's painting: its colour, or nothing (a hole, above the cut-out top). */
	struct FBoardInk
	{
		uint8 R = 0, G = 0, B = 0;
		bool bSolid = false;
		bool operator==(const FBoardInk& O) const { return R == O.R && G == O.G && B == O.B && bSolid == O.bSolid; }
	};

	/** What is painted at (Y, Z) of the board's face: a sailor (left, -Y) and a mermaid (right, +Y) at the seaside under a sun,
	 *  in flat fairground colours; the faces are holes. Painted in code, a cell at a time (no picture, no words). */
	FBoardInk BoardInkAt(float Y, float Z)
	{
		auto Ink = [](uint8 R, uint8 G, uint8 B) { FBoardInk K; K.R = R; K.G = G; K.B = B; K.bSolid = true; return K; };
		auto Sq = [](float V) { return V * V; };
		const float HalfW = 1.1f, Bottom = 0.15f;
		// the cut-out top: a wave crest in the middle, a scroll at each shoulder
		const float Top = 2.12f + 0.1f * FMath::Cos(Y * 2.6f) + 0.05f * FMath::Cos(Y * 9.f);
		if (Z > Top || Z < Bottom || FMath::Abs(Y) > HalfW)
		{
			return FBoardInk();
		}
		const float Ys = Y + BoardHoleY, Ym = Y - BoardHoleY;      // across the sailor and across the mermaid
		const float HoleS = Sq(Ys / BoardHoleRy) + Sq((Z - BoardHoleZ) / BoardHoleRz), HoleM = Sq(Ym / BoardHoleRy) + Sq((Z - BoardHoleZ) / BoardHoleRz);
		if (HoleS < 1.f || HoleM < 1.f)
		{
			return FBoardInk();
		}
		// the frame: red with a cream line inside, along the edges and the top
		const float Edge = FMath::Min(FMath::Min(HalfW - FMath::Abs(Y), Z - Bottom), Top - Z);
		if (Edge < 0.045f) return Ink(196, 44, 40);
		if (Edge < 0.065f) return Ink(240, 228, 200);
		// a dark painted rim round each face
		if (HoleS < 1.35f || HoleM < 1.35f) return Ink(70, 44, 34);
		const FBoardInk Skin = Ink(236, 182, 140);

		// --- the sailor: a white cap with a navy band, a striped vest under a square collar, the arms of a strongman, white bell-bottoms
		{
			const float A = FMath::Abs(Ys);
			if (A < 0.16f && Z > 1.77f && Z < 1.9f && Sq(Ys / 0.16f) + Sq((Z - 1.77f) / 0.12f) < 1.f) return Z < 1.8f ? Ink(30, 40, 80) : Ink(246, 246, 240);
			// the cap's two ribbons down the back of the head
			if (Ys > 0.1f && Ys < 0.16f && Z > 1.62f && Z < 1.78f) return Ink(30, 40, 80);
			if (A < 0.05f && Z > 1.44f && Z < 1.5f) return Skin;          // the neck
			if (A < 0.24f && Z > 1.32f && Z < 1.46f)
			{
				// the collar: navy with two white lines, a red knot in the middle
				if (A < 0.035f && Z < 1.4f) return Ink(196, 44, 40);
				return (A > 0.19f && A < 0.21f) || (Z > 1.34f && Z < 1.355f) ? Ink(246, 246, 240) : Ink(30, 40, 80);
			}
			const float Waist = 0.18f + 0.06f * FMath::Clamp((Z - 0.95f) / 0.4f, 0.f, 1.f);
			if (A < Waist && Z >= 0.95f && Z <= 1.32f)
			{
				return FMath::FloorToInt(Z / 0.05f) % 2 ? Ink(30, 40, 80) : Ink(246, 246, 240);
			}
			// the arms of a strongman: the upper arm out level in a striped sleeve, the forearm up, a fist by the cap
			const bool bStripe = FMath::FloorToInt(Z / 0.05f) % 2 != 0;
			if (A >= Waist && A < 0.34f && Z > 1.2f && Z < 1.31f) return A < 0.29f ? (bStripe ? Ink(30, 40, 80) : Ink(246, 246, 240)) : Skin;
			if (Sq(A - 0.27f) + Sq(Z - 1.33f) < Sq(0.045f)) return Skin;                     // the biceps
			if (A > 0.29f && A < 0.36f && Z >= 1.31f && Z < 1.5f) return Skin;               // the forearm
			if (A > 0.28f && A < 0.37f && Z >= 1.5f && Z < 1.58f) return Ink(214, 160, 120);   // the fist
			if (A > 0.025f && A < 0.17f + 0.05f * FMath::Clamp((0.7f - Z) / 0.3f, 0.f, 1.f) && Z > 0.4f && Z < 0.95f) return Ink(246, 246, 240);
			if (A < 0.2f && A > 0.02f && Z > 0.31f && Z <= 0.4f) return Ink(34, 30, 30);     // the boots
		}
		// --- the mermaid: long copper hair, a shell top, a green tail curling to its fin
		{
			const float A = FMath::Abs(Ym);
			if (Sq(Ym / 0.21f) + Sq((Z - 1.6f) / 0.27f) < 1.f && Z > 1.38f) return Ink(184, 74, 40);
			if (A > 0.13f && A < 0.23f && Z > 1.12f && Z <= 1.45f) return Ink(184, 74, 40);   // the hair down to the waist
			if (A < 0.05f && Z > 1.42f && Z < 1.49f) return Skin;
			if (A < 0.13f && Z > 1.05f && Z <= 1.45f)
			{
				for (float S : { -0.065f, 0.065f })
				{
					if (Sq(Ym - S) + Sq(Z - 1.3f) < Sq(0.055f)) return Ink(250, 160, 176);
				}
				return Skin;
			}
			if (A >= 0.13f && A < 0.18f && Z > 1.05f && Z <= 1.12f) return Skin;             // a hand on the hip
			// the tail: narrowing as it goes down, swinging a little to the right, its scales in two greens
			const float Down = FMath::Clamp((1.05f - Z) / 0.7f, 0.f, 1.f);
			const float Mid = 0.09f * FMath::Sin(Down * PI), Half = 0.13f * (1.f - 0.75f * Down);
			if (Z > 0.35f && Z <= 1.05f && FMath::Abs(Ym - Mid) < Half)
			{
				return (FMath::FloorToInt((Ym - Mid) / 0.05f) + FMath::FloorToInt(Z / 0.05f)) % 2 ? Ink(40, 150, 112) : Ink(28, 120, 92);
			}
			if (Z > 0.22f && Z <= 0.35f && FMath::Abs(Ym - 0.02f) < 0.05f + (0.35f - Z) * 1.4f) return Ink(70, 190, 150);   // the fin
		}
		// --- the seaside: the sun, a gull, the sky, a life ring on the sailor's side, the waves, the sand
		if (Sq(Y + 0.88f) + Sq(Z - 1.9f) < Sq(0.13f)) return Ink(250, 208, 70);
		if (FMath::Abs(Y - 0.02f) < 0.1f && FMath::Abs(Z - 1.96f - 0.4f * FMath::Abs(Y - 0.02f)) < 0.012f) return Ink(50, 50, 60);
		const float RingD = FMath::Sqrt(Sq(Y + 0.9f) + Sq(Z - 0.8f));
		if (RingD > 0.075f && RingD < 0.13f)
		{
			// red and white in eight sectors
			const int32 Sector = FMath::FloorToInt((FMath::Atan2(Z - 0.8f, Y + 0.9f) + PI) / (PI * 0.25f));
			return Sector % 2 ? Ink(246, 246, 240) : Ink(214, 40, 36);
		}
		const float Sea = 0.98f + 0.04f * FMath::Sin(Y * 11.f);
		if (Z > Sea) return Z > 1.7f ? Ink(120, 186, 228) : Ink(150, 204, 236);
		if (Z > Sea - 0.035f) return Ink(240, 246, 250);                                  // the crest's foam
		if (Z > 0.38f + 0.03f * FMath::Sin(Y * 5.f)) return Z > 0.7f ? Ink(40, 112, 172) : Ink(32, 92, 150);
		return Ink(226, 196, 140);
	}

	/** The fair's photo board (weekend_fair.py PHOTO): a painted plywood cut-out, 2.2 m wide, with two holes for faces at 1.62 m,
	 *  on two posts and braces behind. The painted face to +X; whoever poses stands behind it (-X). */
	void PhotoBoard(FMesh& M)
	{
		const float Cell = 0.025f, Front = 0.02f;
		const FSkin Back = Paint(150, 120, 86, 0.8f);
		const int32 NY = 88, NZ = 88;
		for (int32 Row = 0; Row < NZ; Row++)
		{
			const float Z0 = 0.15f + Row * Cell, Z1 = Z0 + Cell;
			// a run of cells of one colour along the row is one quad (the face and the plain back)
			int32 Start = 0;
			FBoardInk Run = BoardInkAt(-1.1f + 0.5f * Cell, Z0 + 0.5f * Cell);
			for (int32 Col = 1; Col <= NY; Col++)
			{
				const FBoardInk Next = Col < NY ? BoardInkAt(-1.1f + (Col + 0.5f) * Cell, Z0 + 0.5f * Cell) : FBoardInk();
				if (Col < NY && Next == Run)
				{
					continue;
				}
				if (Run.bSolid)
				{
					const float Y0 = -1.1f + Start * Cell, Y1 = -1.1f + Col * Cell;
					M.Quad(FVector(Front, Y0, Z0), FVector(Front, Y1, Z0), FVector(Front, Y1, Z1), FVector(Front, Y0, Z1), Paint(Run.R, Run.G, Run.B, 0.7f));
					M.Quad(FVector(-Front, Y0, Z0), FVector(-Front, Y0, Z1), FVector(-Front, Y1, Z1), FVector(-Front, Y1, Z0), Back);
				}
				Start = Col;
				Run = Next;
			}
		}
		// the holes' edges: the plywood's thickness seen round a face
		for (float Hy : { -BoardHoleY, BoardHoleY })
		{
			const int32 N = 16;
			for (int32 I = 0; I < N; I++)
			{
				const float A0 = 2.f * PI * I / N, A1 = 2.f * PI * (I + 1) / N;
				const FVector P0(0, Hy + BoardHoleRy * FMath::Cos(A0), BoardHoleZ + BoardHoleRz * FMath::Sin(A0));
				const FVector P1(0, Hy + BoardHoleRy * FMath::Cos(A1), BoardHoleZ + BoardHoleRz * FMath::Sin(A1));
				// facing in, toward the hole's middle
				M.Quad(P0 + FVector(Front, 0, 0), P1 + FVector(Front, 0, 0), P1 - FVector(Front, 0, 0), P0 - FVector(Front, 0, 0), Paint(186, 150, 104, 0.8f));
			}
		}
		// two posts behind and a brace from each to the ground further back
		for (float Y : { -0.85f, 0.85f })
		{
			M.Bar(FVector(-0.06f, Y, 0), FVector(-0.06f, Y, 1.95f), 0.07f, 0.07f, DarkWood());
			M.Bar(FVector(-0.08f, Y, 1.4f), FVector(-0.75f, Y, 0.0f), 0.05f, 0.05f, DarkWood());
			M.Box(FVector(-0.4f, Y, 0.03f), FVector(0.42f, 0.06f, 0.03f), DarkWood());
		}
		M.Collide(FVector(-0.03f, 0, 1.1f), FVector(0.05f, 1.1f, 1.1f));
	}

	/** A low round fence of posts and two rails, radius R, with a gap of GapDeg about +X (the gate); it blocks the player. */
	void RingFence(FMesh& M, float R, float GapDeg, int32 N)
	{
		const FSkin Rail = Cream(), Post = Paint(196, 44, 40, 0.5f);
		for (int32 I = 0; I < N; I++)
		{
			const float D0 = 360.f * I / N, D1 = 360.f * (I + 1) / N;
			const float Mid = FMath::UnwindDegrees((D0 + D1) * 0.5f);
			const float A0 = FMath::DegreesToRadians(D0), A1 = FMath::DegreesToRadians(D1);
			const FVector P0(FMath::Cos(A0) * R, FMath::Sin(A0) * R, 0), P1(FMath::Cos(A1) * R, FMath::Sin(A1) * R, 0);
			if (FMath::Abs(Mid) < GapDeg * 0.5f)
			{
				continue;
			}
			M.Bar(P0, P0 + FVector(0, 0, 1.0f), 0.05f, 0.05f, Post);
			M.Bar(P1, P1 + FVector(0, 0, 1.0f), 0.05f, 0.05f, Post);
			for (float Z : { 0.5f, 0.95f }) M.Bar(P0 + FVector(0, 0, Z), P1 + FVector(0, 0, Z), 0.035f, 0.05f, Rail);
			const FVector C = (P0 + P1) * 0.5f;
			M.Collide(FVector(C.X, C.Y, 0.6f), FVector(0.06f, (P1 - P0).Size() * 0.5f, 0.6f), Mid);
		}
	}
}

namespace CityKit
{
	bool BuildFairProp(FMesh& M, const FString& Kind, int32 Variant)
	{
		if (Kind == TEXT("tent")) LyudFairKit::Tent(M, Variant);
		else if (Kind == TEXT("cash_booth")) LyudFairKit::CashBooth(M);
		else if (Kind == TEXT("poster")) LyudFairKit::Poster(M);
		else if (Kind == TEXT("cans_booth")) LyudFairKit::CansBooth(M);
		else if (Kind == TEXT("luck_booth")) LyudFairKit::LuckBooth(M);
		else if (Kind == TEXT("rings_booth")) LyudFairKit::RingsBooth(M);
		else if (Kind == TEXT("bench_table")) LyudFairKit::BenchTable(M);
		else if (Kind == TEXT("organ")) LyudFairKit::Organ(M);
		else if (Kind == TEXT("ride_hut")) LyudFairKit::RideHut(M, Variant);
		else if (Kind == TEXT("pole")) LyudFairKit::Pole(M);
		else if (Kind == TEXT("arch")) LyudFairKit::Arch(M);
		else if (Kind == TEXT("photo_board")) LyudFairKit::PhotoBoard(M);
		else return false;
		return true;
	}

	void BuildFairBulb(FMesh& M, int32 Variant)
	{
		M.Sphere(FVector::ZeroVector, 0.05f, 5, LyudFairKit::Bulb(Variant));
		M.Tube(FVector(0, 0, 0.04f), FVector(0, 0, 0.1f), 0.018f, 0.018f, 5, Paint(40, 40, 44, 0.6f), false, false);
	}

	void BuildChainSwingFoot(FMesh& M, float FenceR, float MastTop)
	{
		using namespace LyudFairKit;
		// a round deck, the mast (painted in a spiral of bands), the fence with its gate toward +X
		TArray<FVector2D> Deck = { { 2.0, 0.0 }, { 2.0, 0.22 }, { 0.0, 0.22 } };
		M.Lathe(FVector::ZeroVector, Deck, 24, [&](int32 K, int32 S) { return K == 0 ? Paint(196, 44, 40, 0.5f) : (S % 2 ? Wood() : Paint(150, 108, 70, 0.75f)); });
		const int32 Bands = 10;
		for (int32 S = 0; S < Bands; S++)
		{
			const float Z0 = 0.22f + (MastTop - 0.22f) * S / Bands, Z1 = 0.22f + (MastTop - 0.22f) * (S + 1) / Bands;
			M.Tube(FVector(0, 0, Z0), FVector(0, 0, Z1), 0.24f, 0.24f, 12, S % 2 ? Cream() : Paint(52, 96, 140, 0.5f), false, S == Bands - 1);
		}
		TArray<FVector2D> Collar = { { 0.24, 0.22 }, { 0.5, 0.22 }, { 0.5, 0.5 }, { 0.3, 0.9 }, { 0.24, 0.9 } };
		M.Lathe(FVector::ZeroVector, Collar, 12, [&](int32, int32) { return Brass(); });
		RingFence(M, FenceR, 22.f, 28);
		M.Collide(FVector(0, 0, 1.2f), FVector(0.3f, 0.3f, 1.2f));
	}

	void BuildChainSwingCrown(FMesh& M, float Arm, int32 Seats)
	{
		using namespace LyudFairKit;
		// origin: the mast's axis at the height the chains hang from. A sleeve round the mast, spokes out to the hanging
		// ring, a striped canopy over it with a scalloped skirt and bulbs, a ball on top
		const FSkin Red = Paint(196, 44, 40, 0.6f), Wh = Cream(), Gold = Brass();
		M.Tube(FVector(0, 0, -0.5f), FVector(0, 0, 0.95f), 0.3f, 0.3f, 12, Gold, true, true);
		const float Rim = Arm + 0.32f;
		for (int32 I = 0; I < Seats; I++)
		{
			const float A = 2 * PI * I / Seats;
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
			M.Bar(Out * 0.28f + FVector(0, 0, 0.08f), Out * Arm, 0.06f, 0.06f, Wh);
			M.Bar(Out * 0.28f + FVector(0, 0, 0.9f), Out * Arm, 0.025f, 0.025f, Steel());
			const float A1 = 2 * PI * (I + 1) / Seats;
			M.Bar(Out * Arm, FVector(FMath::Cos(A1), FMath::Sin(A1), 0) * Arm, 0.05f, 0.05f, Gold);
			// the eye the chains hang from, a painted panel on the skirt, bulbs
			M.Sphere(Out * Arm - FVector(0, 0, 0.03f), 0.04f, 5, Steel());
			for (int32 B = 0; B < 3; B++)
			{
				const float Ab = A + 2 * PI * (B + 0.5f) / (Seats * 3);
				M.Sphere(FVector(FMath::Cos(Ab) * (Rim + 0.03f), FMath::Sin(Ab) * (Rim + 0.03f), 0.08f), 0.05f, 5, Bulb(I * 3 + B));
			}
		}
		TArray<FVector2D> Canopy = { { Rim, 0.0 }, { Rim, 0.34 }, { 0.0, 1.5 } };
		M.Lathe(FVector::ZeroVector, Canopy, Seats * 2, [&](int32, int32 S) { return (S / 2) % 2 ? Red : Wh; });
		TArray<FVector2D> Under = { { 0.0, 1.47 }, { Rim - 0.02, 0.32 } };
		M.Lathe(FVector::ZeroVector, Under, Seats * 2, [&](int32, int32 S) { FSkin K = (S / 2) % 2 ? Red : Wh; K.Color *= 0.55f; return K; });
		// the evening's lamps: a row up every seam of the canopy to the top (over each spoke) and a ring round its rim, all
		// in this mesh, so they turn with the crown (no light of their own: the glass glows)
		const FVector2D Foot(Rim, 0.34), Along = FVector2D(0.0, 1.5) - Foot;      // the canopy's slope (r, z)
		const FVector2D Normal = FVector2D(Along.Y, -Along.X).GetSafeNormal();        // off it: away from the mast, up
		const int32 PerSeam = FMath::Max(3, FMath::RoundToInt32(Along.Size() * 0.85 / 0.5));
		for (int32 I = 0; I < Seats; I++)
		{
			const float A = 2 * PI * I / Seats;
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
			for (int32 K = 0; K < PerSeam; K++)
			{
				const FVector2D P = Foot + Along * (0.04 + 0.84 * K / (PerSeam - 1)) + Normal * 0.04;
				M.Sphere(Out * P.X + FVector(0, 0, P.Y), 0.04f, 5, Bulb(I + K));
			}
			for (int32 B = 0; B < 2; B++)
			{
				const float Ab = A + 2 * PI * (B + 1) / (Seats * 3);
				M.Sphere(FVector(FMath::Cos(Ab) * (Rim + 0.04f), FMath::Sin(Ab) * (Rim + 0.04f), 0.37f), 0.04f, 5, Bulb(I * 2 + B + 2));
			}
		}
		M.Sphere(FVector(0, 0, 1.58f), 0.14f, 8, LyudFairKit::Lamp(255, 220, 130));
	}

	void BuildChainSeat(FMesh& M, float Chain, int32 Variant)
	{
		using namespace LyudFairKit;
		// origin: where it hangs. Two chains down to a little chair whose seat top is Chain below (the sitter faces +X)
		const FSkin Ch = Steel(), Seat = Trade(Variant), Fe = Cream();
		for (float Y : { -0.21f, 0.21f })
		{
			M.Bar(FVector(0, 0, 0), FVector(-0.16f, Y, -Chain + 0.55f), 0.012f, 0.012f, Ch);
			M.Bar(FVector(0, 0, 0), FVector(0.16f, Y, -Chain + 0.28f), 0.012f, 0.012f, Ch);
			M.Bar(FVector(-0.2f, Y, -Chain), FVector(-0.2f, Y, -Chain + 0.55f), 0.025f, 0.025f, Fe);
			M.Bar(FVector(-0.2f, Y, -Chain + 0.26f), FVector(0.2f, Y, -Chain + 0.26f), 0.022f, 0.022f, Fe);
			M.Bar(FVector(0.2f, Y, -Chain), FVector(0.2f, Y, -Chain + 0.28f), 0.022f, 0.022f, Fe);
		}
		M.Box(FVector(0, 0, -Chain - 0.015f), FVector(0.21f, 0.22f, 0.015f), Seat, FRotator::ZeroRotator, true);
		M.Box(FVector(-0.2f, 0, -Chain + 0.36f), FVector(0.012f, 0.21f, 0.17f), Seat, FRotator::ZeroRotator, true);
		// the bar across the lap
		M.Bar(FVector(0.2f, -0.21f, -Chain + 0.27f), FVector(0.2f, 0.21f, -Chain + 0.27f), 0.018f, 0.018f, Ch);
	}

	void BuildBoatsFrame(FMesh& M, int32 Boats, float Gap, float Beam)
	{
		using namespace LyudFairKit;
		// the beam runs along Y at Beam; an A-frame at each end and between the boats, a cross-bar the boats stop against,
		// a bell at the top of the first boat's swing (toward +X), a deck with steps, a fence with the gate toward +X
		const FSkin Fe = Paint(52, 96, 140, 0.5f), Wh = Cream(), Red = Paint(196, 44, 40, 0.5f);
		const float Half = (Boats - 1) * Gap * 0.5f + Gap * 0.5f + 0.15f;
		M.Tube(FVector(0, -Half, Beam), FVector(0, Half, Beam), 0.09f, 0.09f, 10, Red, true, true);
		for (int32 I = 0; I <= Boats; I++)
		{
			const float Y = -Half + 2 * Half * I / Boats;
			for (float X : { -2.3f, 2.3f })
			{
				M.Bar(FVector(X, Y, 0.0f), FVector(0, Y, Beam + 0.1f), 0.12f, 0.12f, I % 2 ? Wh : Fe);
				M.Box(FVector(X, Y, 0.06f), FVector(0.25f, 0.25f, 0.06f), Paint(70, 76, 84, 0.7f));
				M.Collide(FVector(X * 0.8f, Y, 0.7f), FVector(0.3f, 0.12f, 0.7f));
			}
			M.Bar(FVector(-1.35f, Y, Beam * 0.42f), FVector(1.35f, Y, Beam * 0.42f), 0.07f, 0.07f, Wh);
			M.Sphere(FVector(0, Y, Beam + 0.22f), 0.1f, 8, LyudFairKit::Lamp(255, 220, 150));
		}
		for (int32 I = 0; I < Boats * 6; I++) M.Sphere(FVector(0.0f, -Half + 2 * Half * (I + 0.5f) / (Boats * 6), Beam + 0.13f), 0.045f, 5, Bulb(I));
		// the evening's lamps: a row down the outer face of every leg of the A-frames, from the beam to a man's height
		for (int32 I = 0; I <= Boats; I++)
		{
			const float Y = -Half + 2 * Half * I / Boats;
			for (float X : { -2.3f, 2.3f })
			{
				const FVector Low(X, Y, 0.0f), Top(0, Y, Beam + 0.1f);
				const FVector Face = FVector(X > 0.f ? Top.Z - Low.Z : Low.Z - Top.Z, 0.f, FMath::Abs(X)).GetSafeNormal();    // off the leg: outward, up
				const int32 N = 9;
				for (int32 K = 0; K < N; K++)
				{
					const float T = 0.3f + 0.65f * K / (N - 1);
					M.Sphere(FMath::Lerp(Low, Top, T) + Face * 0.11f, 0.04f, 5, Bulb(I * 2 + K));
				}
			}
		}
		// the deck between the frames: boarding boards either side of the boats' way
		for (float X : { -1.9f, 1.9f }) M.Box(FVector(X, 0, 0.12f), FVector(0.55f, Half - 0.2f, 0.12f), Wood());
		M.Collide(FVector(0, -Half, 1.0f), FVector(2.3f, 0.12f, 1.0f));
		M.Collide(FVector(0, Half, 1.0f), FVector(2.3f, 0.12f, 1.0f));
		// the bell on an arm over the first boat's forward swing
		const float By = -(Boats - 1) * Gap * 0.5f;
		M.Bar(FVector(0, By - Gap * 0.5f, Beam + 0.1f), FVector(2.9f, By - Gap * 0.5f + 0.3f, Beam - 0.6f), 0.05f, 0.05f, Wh);
		TArray<FVector2D> Bell = { { 0.13, -0.2 }, { 0.1, -0.08 }, { 0.03, 0.0 } };
		M.Lathe(FVector(2.9f, By - Gap * 0.5f + 0.35f, Beam - 0.62f), Bell, 10, [&](int32, int32) { return Brass(); });
	}

	void BuildSwingBoat(FMesh& M, float Hang, int32 Variant)
	{
		using namespace LyudFairKit;
		// origin: its pivot on the beam; it swings along X. Four rods down to a boat whose two seats (their tops Hang below,
		// 0.62 m either side of the middle) face each other; a painted hull with a raised prow and stern
		const FSkin Rod = Steel(), Hull = Trade(Variant + 1), Trim = Cream(), Bench = Wood();
		const float Z = -Hang;
		for (float X : { -0.85f, 0.85f }) for (float Y : { -0.36f, 0.36f }) M.Bar(FVector(0, Y * 0.4f, 0), FVector(X, Y, Z + 0.45f), 0.022f, 0.022f, Rod);
		// the hull: floor, sides, the raised ends
		M.Box(FVector(0, 0, Z - 0.4f), FVector(0.95f, 0.36f, 0.02f), Hull, FRotator::ZeroRotator, true);
		for (float Y : { -0.38f, 0.38f })
		{
			M.Box(FVector(0, Y, Z - 0.1f), FVector(1.0f, 0.02f, 0.32f), Hull, FRotator::ZeroRotator, true);
			M.Box(FVector(0, Y, Z + 0.23f), FVector(1.02f, 0.03f, 0.025f), Trim, FRotator::ZeroRotator, true);
		}
		for (float X : { -1.0f, 1.0f })
		{
			M.Box(FVector(X, 0, Z + 0.0f), FVector(0.02f, 0.38f, 0.42f), Hull, FRotator::ZeroRotator, true);
			M.Box(FVector(X * 1.12f, 0, Z + 0.2f), FVector(0.14f, 0.3f, 0.03f), Trim, FRotator(X > 0 ? 35.f : -35.f, 0.f, 0.f), true);
			M.Sphere(FVector(X * 1.22f, 0, Z + 0.34f), 0.07f, 6, LyudFairKit::Lamp(255, 214, 130));
		}
		for (float X : { -0.72f, 0.72f })
		{
			M.Box(FVector(X, 0, Z - 0.02f), FVector(0.2f, 0.36f, 0.02f), Bench, FRotator::ZeroRotator, true);
			M.Box(FVector(X, 0, Z - 0.21f), FVector(0.18f, 0.34f, 0.19f), Hull, FRotator::ZeroRotator, false);
		}
		// the rails the riders hold: a bar across the middle at chest height
		M.Bar(FVector(0, -0.36f, Z + 0.45f), FVector(0, 0.36f, Z + 0.45f), 0.02f, 0.02f, Rod);
		for (float Y : { -0.36f, 0.36f }) M.Bar(FVector(0, Y, Z + 0.23f), FVector(0, Y, Z + 0.45f), 0.02f, 0.02f, Rod);
	}
}
