#include "LyudInventory.h"

#include "BoothOwner.h"
#include "Fishing/FishingModel.h"
#include "BottleItem.h"
#include "LyudGoodsItem.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HeroCharacter.h"
#include "HeroReachComponent.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LyudGameMenu.h"
#include "LyudSave.h"
#include "LyudText.h"
#include "Audio/LyudSoundscape.h"
#include "Birds/BirdFeeder.h"
#include "UI/LyudGameScreen.h"
#include "UI/LyudHudLayout.h"
#include "UI/LyudQuests.h"
#include "UI/LyudUIStyle.h"
#include "UI/SLyudFade.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "UI/LyudLeaveKey.h"

// ------------------------------------------------------------------ the item table

namespace
{
	TArray<FLyudItemDef> MakeDefs()
	{
		TArray<FLyudItemDef> D;
		auto Drink = [&D](const TCHAR* Id, const TCHAR* Flavor)
		{
			FLyudItemDef I;
			I.Id = Id;
			I.Kind = ELyudItemKind::Drink;
			I.Leaves = TEXT("empty_bottle");
			I.Flavor = Flavor;
			I.Radius = ABottleItem::BodyRadius;
			I.HalfLength = 6.f;
			D.Add(I);
		};
		Drink(TEXT("drink_baikal"), TEXT("baikal"));
		Drink(TEXT("drink_dyushes"), TEXT("dyushes"));
		Drink(TEXT("drink_buratino"), TEXT("buratino"));
		Drink(TEXT("drink_tarkhun"), TEXT("tarkhun"));
		FLyudItemDef Empty;
		Empty.Id = TEXT("empty_bottle");
		Empty.Flavor = TEXT("baikal");
		D.Add(Empty);
		FLyudItemDef Apple;
		Apple.Id = TEXT("apple");
		Apple.Kind = ELyudItemKind::Food;
		Apple.Radius = 3.8f;
		D.Add(Apple);
		// a paper bag of seeds and millet from the vending machine; each unit is one handful for one bird
		FLyudItemDef Feed;
		Feed.Id = TEXT("bird_feed");
		Feed.Kind = ELyudItemKind::Feed;
		Feed.Radius = 4.f;
		Feed.Slot = ELyudEquipSlot::Hand;
		D.Add(Feed);
		// goods sold from the stations' vending machines and kiosks (blender/transport lobby, docs/transport.md "Lobbies"): look, size cm, colour, price
		auto Good = [&D](const TCHAR* Id, ELyudItemKind Kind, ELyudItemLook Look, FVector Size, FLinearColor Tint, int32 Price, float Radius, const TCHAR* Leaves = nullptr)
		{
			FLyudItemDef I;
			I.Id = Id;
			I.Kind = Kind;
			I.Look = Look;
			I.Size = Size;
			I.Tint = Tint;
			I.Price = Price;
			I.Radius = Radius;
			if (Leaves)
			{
				I.Leaves = Leaves;
			}
			D.Add(I);
		};
		using K = ELyudItemKind;
		using L = ELyudItemLook;
		Good(TEXT("water"), K::Drink, L::Bottle, FVector(6.4f, 6.4f, 22.f), FLinearColor(0.55f, 0.75f, 0.85f), 20, 3.2f);
		Good(TEXT("coffee"), K::Drink, L::Cup, FVector(7.f, 7.f, 11.f), FLinearColor(0.9f, 0.88f, 0.82f), 30, 3.5f);
		Good(TEXT("tea"), K::Drink, L::Glass, FVector(6.f, 6.f, 9.f), FLinearColor(0.55f, 0.3f, 0.1f), 15, 3.f);
		Good(TEXT("chips"), K::Food, L::Pack, FVector(4.f, 13.f, 20.f), FLinearColor(0.85f, 0.45f, 0.12f), 35, 5.f);
		Good(TEXT("chocolate"), K::Food, L::Flat, FVector(1.2f, 8.f, 16.f), FLinearColor(0.1f, 0.2f, 0.55f), 25, 4.f);
		Good(TEXT("cookies"), K::Food, L::Pack, FVector(3.f, 8.f, 14.f), FLinearColor(0.78f, 0.6f, 0.28f), 20, 4.f);
		Good(TEXT("ice_cream"), K::Food, L::Cone, FVector(5.5f, 5.5f, 15.f), FLinearColor(0.95f, 0.9f, 0.75f), 30, 3.f);
		Good(TEXT("pie"), K::Food, L::Pack, FVector(3.5f, 8.f, 11.f), FLinearColor(0.75f, 0.5f, 0.2f), 18, 4.f);
		Good(TEXT("seeds"), K::Food, L::Pack, FVector(4.f, 9.f, 15.f), FLinearColor(0.82f, 0.74f, 0.55f), 10, 4.f);
		Good(TEXT("candy"), K::Food, L::Pack, FVector(2.5f, 9.f, 12.f), FLinearColor(0.7f, 0.15f, 0.2f), 8, 4.f);
		Good(TEXT("magazine_science"), K::Misc, L::Flat, FVector(0.6f, 20.f, 27.f), FLinearColor(0.2f, 0.3f, 0.55f), 40, 4.f);
		Good(TEXT("magazine_travel"), K::Misc, L::Flat, FVector(0.6f, 20.f, 27.f), FLinearColor(0.15f, 0.45f, 0.5f), 40, 4.f);
		Good(TEXT("daily_paper"), K::Misc, L::Flat, FVector(0.5f, 24.f, 32.f), FLinearColor(0.75f, 0.72f, 0.65f), 5, 4.f);
		// the Mayak lighthouse keeper's errand (docs/lighthouse.md): a litre tin of lamp paraffin, sold at the hardware shop
		Good(TEXT("paraffin"), K::Misc, L::Bottle, FVector(9.f, 9.f, 17.f), FLinearColor(0.62f, 0.12f, 0.08f), 25, 4.5f);
		Good(TEXT("postcard"), K::Misc, L::Flat, FVector(0.2f, 10.f, 15.f), FLinearColor(0.8f, 0.78f, 0.7f), 4, 3.f);
		Good(TEXT("badge"), K::Misc, L::Flat, FVector(0.5f, 3.f, 3.5f), FLinearColor(0.8f, 0.6f, 0.15f), 12, 2.f);
		Good(TEXT("amber_charm"), K::Misc, L::Flat, FVector(1.2f, 3.5f, 4.5f), FLinearColor(0.9f, 0.5f, 0.05f), 90, 2.f);
		// picked up on the waterline (docs/beach.md, ULyudBeach): a shell any day, amber after a storm
		Good(TEXT("seashell"), K::Misc, L::Flat, FVector(1.5f, 4.5f, 5.f), FLinearColor(0.88f, 0.82f, 0.74f), 3, 2.f);
		Good(TEXT("amber_piece"), K::Misc, L::Flat, FVector(1.5f, 2.5f, 3.f), FLinearColor(0.85f, 0.5f, 0.08f), 25, 1.5f);
		// the rare find after a storm (BeachModel's EFind::AmberFly), sold at the souvenir counter; and the kiosk's paper flag
		// that tops a finished sandcastle (docs/beach.md "Children at the castle")
		Good(TEXT("amber_fly"), K::Misc, L::Flat, FVector(1.5f, 2.5f, 3.f), FLinearColor(0.95f, 0.62f, 0.12f), 150, 1.5f);
		Good(TEXT("sand_flag"), K::Misc, L::Flat, FVector(0.4f, 8.f, 22.f), FLinearColor(0.85f, 0.15f, 0.12f), 3, 2.f);
		// the sanatorium's diploma for a full course of cure (docs/city_interiors.md "Stays"): a stiff sheet; carried, it lengthens
		// the hero's breath underwater (ULyudSwimComponent's air)
		Good(TEXT("san_diploma"), K::Misc, L::Flat, FVector(0.3f, 21.f, 15.f), FLinearColor(0.92f, 0.86f, 0.7f), 0, 3.f);
		// the ornithological guide from the Academgorodok library's desk (docs/bird_guide.md): a cloth-bound book with a map of the live birds
		Good(TEXT("bird_guide"), K::Misc, L::Flat, FVector(2.2f, 14.f, 21.f), FLinearColor(0.18f, 0.32f, 0.22f), 60, 4.f);
		// the angler's book from the Gastronom (docs/fishing.md): every fish one can catch, and the hero's own catches and records in it
		Good(TEXT("fish_book"), K::Misc, L::Flat, FVector(1.6f, 12.f, 18.f), FLinearColor(0.2f, 0.26f, 0.33f), 40, 4.f);
		// a classic on loan from the town library (docs/books.md): one per book, ULyudBooks keeps which ones; never sold
		Good(TEXT("library_book"), K::Misc, L::Flat, FVector(2.4f, 13.f, 20.f), FLinearColor(0.42f, 0.16f, 0.12f), 0, 4.f);
		// the hero's guitar (docs/instruments.md): bought at the «Волна» records shop, played from the diary ("Play"), best by a bonfire
		Good(TEXT("guitar"), K::Misc, L::Flat, FVector(10.f, 36.f, 100.f), FLinearColor(0.72f, 0.42f, 0.18f), 180, 4.f);
		// records (docs/music.md): a long-playing record in its sleeve, one track of the game's music each (tools/music/content.json);
		// bought at the «Волна» records shop and the department store, played on record players (ULyudMusic)
		Good(TEXT("record_dawn_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.85f, 0.62f, 0.42f), 45, 4.f);
		Good(TEXT("record_dawn_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.78f, 0.80f, 0.86f), 45, 4.f);
		Good(TEXT("record_day_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.95f, 0.82f, 0.35f), 40, 4.f);
		Good(TEXT("record_day_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.55f, 0.60f, 0.66f), 40, 4.f);
		Good(TEXT("record_day_3"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.45f, 0.68f, 0.80f), 40, 4.f);
		Good(TEXT("record_dusk_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.85f, 0.45f, 0.22f), 45, 4.f);
		Good(TEXT("record_dusk_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.62f, 0.32f, 0.40f), 45, 4.f);
		Good(TEXT("record_night_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.12f, 0.16f, 0.32f), 45, 4.f);
		Good(TEXT("record_night_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.30f, 0.25f, 0.45f), 45, 4.f);
		Good(TEXT("record_rain_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.40f, 0.46f, 0.50f), 50, 4.f);
		Good(TEXT("record_rain_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.32f, 0.42f, 0.40f), 50, 4.f);
		Good(TEXT("record_storm_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.20f, 0.22f, 0.26f), 55, 4.f);
		Good(TEXT("record_snow_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.88f, 0.92f, 0.96f), 50, 4.f);
		Good(TEXT("record_sea_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.18f, 0.40f, 0.55f), 45, 4.f);
		// the sea railway's card ticket (the halts' ticket boxes) and the same punched by the conductor, a keepsake (docs/railway.md)
		Good(TEXT("rail_ticket"), K::Misc, L::Flat, FVector(0.1f, 3.f, 5.7f), FLinearColor(0.78f, 0.86f, 0.62f), 5, 2.f);
		Good(TEXT("rail_ticket_punched"), K::Misc, L::Flat, FVector(0.1f, 3.f, 5.7f), FLinearColor(0.72f, 0.8f, 0.58f), 0, 2.f);
		// the motor ship «Полдень» (docs/ship.md): the cruise's three tickets (taken at the gangway by ULyudCruise), the cabin key
		// (handed in on going ashore), the bar's milk cocktail, the ship's postcard and the diploma the captain gives on Sunday
		Good(TEXT("cruise_ticket_hold"), K::Misc, L::Flat, FVector(0.1f, 7.f, 14.f), FLinearColor(0.82f, 0.80f, 0.70f), 90, 3.f);
		Good(TEXT("cruise_ticket"), K::Misc, L::Flat, FVector(0.1f, 7.f, 14.f), FLinearColor(0.66f, 0.80f, 0.88f), 150, 3.f);
		Good(TEXT("cruise_ticket_lux"), K::Misc, L::Flat, FVector(0.1f, 7.f, 14.f), FLinearColor(0.95f, 0.88f, 0.62f), 300, 3.f);
		Good(TEXT("cabin_key"), K::Misc, L::Pack, FVector(1.5f, 3.5f, 11.f), FLinearColor(0.78f, 0.62f, 0.28f), 0, 2.f);
		Good(TEXT("milk_cocktail"), K::Drink, L::Glass, FVector(7.f, 7.f, 15.f), FLinearColor(0.98f, 0.90f, 0.78f), 22, 3.6f);
		Good(TEXT("ship_postcard"), K::Misc, L::Flat, FVector(0.2f, 10.f, 15.f), FLinearColor(0.70f, 0.82f, 0.90f), 6, 3.f);
		Good(TEXT("cruise_diploma"), K::Misc, L::Flat, FVector(0.2f, 21.f, 30.f), FLinearColor(0.96f, 0.93f, 0.84f), 0, 4.f);
		// the Rassvet's ticket stub: torn at the door of every session, kept (docs/cinema.md)
		Good(TEXT("ticket_stub"), K::Misc, L::Flat, FVector(0.1f, 3.5f, 6.f), FLinearColor(0.86f, 0.56f, 0.6f), 0, 2.f);
		// the cable car's travel card, a stamp per station punched on the halls' desks; the lost and found's things, carried to their
		// owners (docs/front_door.md)
		Good(TEXT("travel_card"), K::Misc, L::Flat, FVector(0.1f, 5.5f, 8.5f), FLinearColor(0.88f, 0.8f, 0.6f), 0, 2.f);
		Good(TEXT("lost_umbrella"), K::Misc, L::Pack, FVector(5.f, 5.f, 34.f), FLinearColor(0.12f, 0.23f, 0.37f), 0, 4.f);
		Good(TEXT("lost_mitten"), K::Misc, L::Flat, FVector(2.f, 10.f, 14.f), FLinearColor(0.69f, 0.19f, 0.19f), 0, 3.f);
		Good(TEXT("lost_scarf"), K::Misc, L::Pack, FVector(6.f, 16.f, 20.f), FLinearColor(0.85f, 0.64f, 0.25f), 0, 4.f);
		Good(TEXT("lost_glasses"), K::Misc, L::Flat, FVector(1.5f, 6.f, 14.f), FLinearColor(0.12f, 0.12f, 0.12f), 0, 3.f);
		Good(TEXT("lost_keys"), K::Misc, L::Flat, FVector(1.f, 4.f, 7.f), FLinearColor(0.72f, 0.63f, 0.25f), 0, 2.f);
		Good(TEXT("lost_bear"), K::Misc, L::Pack, FVector(10.f, 12.f, 18.f), FLinearColor(0.54f, 0.35f, 0.17f), 0, 5.f);
		// the yard keeper's whistle, lost in the autumn leaves of yard 1 (the town quest tq3_whistle, docs/quests.md): a pickup
		Good(TEXT("keeper_whistle"), K::Misc, L::Flat, FVector(1.2f, 2.f, 6.f), FLinearColor(0.72f, 0.7f, 0.62f), 0, 2.f);
		Good(TEXT("record_club_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.25f, 0.15f, 0.35f), 60, 4.f);
		Good(TEXT("record_club_2"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.10f, 0.45f, 0.42f), 60, 4.f);
		Good(TEXT("record_club_3"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.15f, 0.20f, 0.25f), 60, 4.f);
		Good(TEXT("record_flight_1"), K::Misc, L::Flat, FVector(0.4f, 31.f, 31.f), FLinearColor(0.55f, 0.78f, 0.92f), 55, 4.f);
		// winter play (docs/winter_play.md): the banya's birch venik and towel, a carrot and coal for a snowman's face
		Good(TEXT("birch_venik"), K::Misc, L::Pack, FVector(8.f, 20.f, 52.f), FLinearColor(0.40f, 0.52f, 0.24f), 8, 9.f);
		Good(TEXT("banya_towel"), K::Misc, L::Pack, FVector(5.f, 22.f, 30.f), FLinearColor(0.93f, 0.90f, 0.84f), 30, 8.f);
		Good(TEXT("carrot"), K::Misc, L::Pack, FVector(3.f, 3.f, 16.f), FLinearColor(0.95f, 0.48f, 0.10f), 3, 2.f);
		Good(TEXT("coal"), K::Misc, L::Pack, FVector(3.f, 3.f, 3.f), FLinearColor(0.05f, 0.05f, 0.05f), 0, 2.f);
		// the yacht school (docs/yacht_school.md "Words, quests, items (part G)"): the member's card given on joining, the bosun's
		// small goods, the keepsake pennant of the full stamp set, the things for the bosun's boat and three finds of the quests
		Good(TEXT("sail_card"), K::Misc, L::Flat, FVector(0.5f, 7.5f, 10.5f), FLinearColor(0.10f, 0.22f, 0.50f), 0, 3.f);
		Good(TEXT("sail_gloves"), K::Misc, L::Flat, FVector(3.f, 11.f, 19.f), FLinearColor(0.20f, 0.22f, 0.26f), 120, 4.f);
		Good(TEXT("knot_cord"), K::Misc, L::Pack, FVector(3.f, 8.f, 8.f), FLinearColor(0.88f, 0.84f, 0.72f), 6, 3.f);
		Good(TEXT("bailer"), K::Misc, L::Pack, FVector(11.f, 13.f, 24.f), FLinearColor(0.85f, 0.25f, 0.12f), 15, 6.f);
		Good(TEXT("sail_pennant"), K::Misc, L::Flat, FVector(0.3f, 18.f, 30.f), FLinearColor(0.95f, 0.93f, 0.86f), 0, 4.f);
		Good(TEXT("sail_book"), K::Misc, L::Flat, FVector(1.2f, 10.f, 15.f), FLinearColor(0.12f, 0.25f, 0.42f), 35, 3.f);
		Good(TEXT("brass_screws"), K::Misc, L::Pack, FVector(4.f, 6.f, 8.f), FLinearColor(0.80f, 0.62f, 0.22f), 18, 3.f);
		Good(TEXT("yacht_varnish"), K::Misc, L::Pack, FVector(10.f, 10.f, 12.f), FLinearColor(0.72f, 0.45f, 0.12f), 65, 5.f);
		Good(TEXT("lucky_whistle"), K::Misc, L::Pack, FVector(1.8f, 2.2f, 5.5f), FLinearColor(0.95f, 0.82f, 0.12f), 0, 2.f);
		Good(TEXT("bottle_letter"), K::Misc, L::Bottle, FVector(8.f, 8.f, 28.f), FLinearColor(0.16f, 0.36f, 0.22f), 0, 4.f);
		Good(TEXT("race_mark"), K::Misc, L::Pack, FVector(14.f, 34.f, 40.f), FLinearColor(0.95f, 0.42f, 0.08f), 0, 9.f);
		// the Academgorodok's grocery (docs/bird_taming.md "Feeds and the feeder"): feeds for the rarer birds (each unit a handful,
		// held in the hand like the vending machine's seeds; what each bird thinks of them is Content/BirdsData/feeds.json),
		// the feeder to put them in, and bread and kefir for the hero
		auto FeedGood = [&D](const TCHAR* Id, FVector Size, FLinearColor Tint, int32 Price)
		{
			FLyudItemDef I;
			I.Id = Id;
			I.Kind = ELyudItemKind::Feed;
			I.Slot = ELyudEquipSlot::Hand;
			I.Look = ELyudItemLook::Pack;
			I.Size = Size;
			I.Tint = Tint;
			I.Price = Price;
			I.Radius = 4.f;
			D.Add(I);
		};
		FeedGood(TEXT("feed_suet"), FVector(4.f, 9.f, 9.f), FLinearColor(0.2f, 0.36f, 0.22f), 25);
		FeedGood(TEXT("feed_niger"), FVector(3.f, 9.f, 14.f), FLinearColor(0.75f, 0.55f, 0.15f), 30);
		FeedGood(TEXT("feed_rowan"), FVector(3.f, 9.f, 14.f), FLinearColor(0.6f, 0.1f, 0.08f), 25);
		FeedGood(TEXT("feed_mealworm"), FVector(4.f, 8.f, 11.f), FLinearColor(0.42f, 0.28f, 0.16f), 35);
		FeedGood(TEXT("feed_grain"), FVector(5.f, 11.f, 17.f), FLinearColor(0.5f, 0.68f, 0.85f), 15);
		FeedGood(TEXT("feed_peanuts"), FVector(5.f, 10.f, 15.f), FLinearColor(0.85f, 0.4f, 0.1f), 30);
		Good(TEXT("bread_loaf"), K::Food, L::Pack, FVector(8.f, 10.f, 28.f), FLinearColor(0.82f, 0.6f, 0.32f), 12, 5.f);
		Good(TEXT("kefir"), K::Drink, L::Bottle, FVector(6.4f, 6.4f, 20.f), FLinearColor(0.92f, 0.93f, 0.9f), 14, 3.2f);
		// street food (docs/food.md): Adyghe cheese from the tent by the club's door (a smoked braid, a small and a big round), boiled
		// corn from the stall in the Academgorodok; held in the hand and eaten by bites (ULyudFoodSubsystem: their own bite-stage
		// meshes, the look here is only a fallback)
		Good(TEXT("corn_cob"), K::Food, L::Pack, FVector(5.f, 5.f, 20.f), FLinearColor(0.95f, 0.78f, 0.25f), 15, 2.6f);
		Good(TEXT("cheese_braid"), K::Food, L::Pack, FVector(3.5f, 4.5f, 22.f), FLinearColor(0.8f, 0.5f, 0.2f), 25, 2.f);
		Good(TEXT("cheese_round_small"), K::Food, L::Pack, FVector(11.f, 11.f, 5.f), FLinearColor(0.95f, 0.93f, 0.86f), 40, 5.5f);
		Good(TEXT("cheese_round_big"), K::Food, L::Pack, FVector(17.f, 17.f, 7.5f), FLinearColor(0.95f, 0.93f, 0.86f), 110, 8.5f);
		// cigarettes (docs/smoking.md): one item per pack of ten (the open pack's share left in Started), taken out into the hand by
		// ULyudSmoking; the lighter lights them
		FLyudItemDef Cigs;
		Cigs.Id = TEXT("cigarettes");
		Cigs.Slot = ELyudEquipSlot::Hand;
		Cigs.Look = ELyudItemLook::Pack;
		Cigs.Size = FVector(1.8f, 4.2f, 8.8f);
		Cigs.Tint = FLinearColor(0.09f, 0.17f, 0.34f);
		Cigs.Price = 35;
		Cigs.Radius = 2.2f;
		D.Add(Cigs);
		Good(TEXT("lighter"), K::Misc, L::Pack, FVector(1.1f, 2.4f, 7.3f), FLinearColor(0.95f, 0.45f, 0.05f), 10, 1.3f);
		// the town's everyday goods (docs/city_new_goods.md): sold in the shops of tools/city/content (bakeries, the market, cafes,
		// the pharmacy, haberdashery, toys, books, souvenirs); edible ones eaten by bites like the kiosk food (Content/Food/food.json)
		Good(TEXT("bread_rye"), K::Food, L::Pack, FVector(9.f, 11.f, 20.f), FLinearColor(0.3f, 0.2f, 0.12f), 10, 5.5f);
		Good(TEXT("bubliki"), K::Food, L::Pack, FVector(4.f, 16.f, 22.f), FLinearColor(0.8f, 0.55f, 0.25f), 15, 6.f);
		Good(TEXT("vatrushka"), K::Food, L::Pack, FVector(4.f, 10.f, 10.f), FLinearColor(0.88f, 0.66f, 0.35f), 10, 5.f);
		Good(TEXT("pastry"), K::Food, L::Pack, FVector(5.f, 7.f, 7.f), FLinearColor(0.95f, 0.85f, 0.7f), 22, 3.5f);
		Good(TEXT("donuts"), K::Food, L::Pack, FVector(5.f, 10.f, 16.f), FLinearColor(0.85f, 0.65f, 0.4f), 15, 5.f);
		Good(TEXT("cheburek"), K::Food, L::Pack, FVector(3.f, 12.f, 20.f), FLinearColor(0.82f, 0.6f, 0.3f), 20, 6.f);
		Good(TEXT("pelmeni_portion"), K::Food, L::Pack, FVector(4.f, 16.f, 16.f), FLinearColor(0.95f, 0.9f, 0.8f), 30, 8.f);
		Good(TEXT("sandwich"), K::Food, L::Pack, FVector(3.f, 9.f, 12.f), FLinearColor(0.95f, 0.8f, 0.45f), 12, 4.f);
		Good(TEXT("gingerbread"), K::Food, L::Pack, FVector(2.5f, 8.f, 10.f), FLinearColor(0.72f, 0.48f, 0.25f), 8, 4.f);
		// (on a stick, in the fist: City/LyudFairGoods builds them; a Lolly's Size is its width, thickness and height)
		Good(TEXT("lollipop"), K::Food, L::Lolly, FVector(5.f, 0.6f, 15.f), FLinearColor(0.9f, 0.45f, 0.1f), 5, 2.f);
		Good(TEXT("candy_floss"), K::Food, L::Stick, FVector(14.f, 14.f, 32.f), FLinearColor(0.98f, 0.75f, 0.85f), 10, 7.f);
		Good(TEXT("eskimo"), K::Food, L::Pack, FVector(2.5f, 5.f, 14.f), FLinearColor(0.75f, 0.75f, 0.8f), 22, 2.5f);
		Good(TEXT("milkshake"), K::Drink, L::Glass, FVector(7.f, 7.f, 14.f), FLinearColor(0.98f, 0.94f, 0.88f), 20, 3.6f);
		Good(TEXT("kvass"), K::Drink, L::Glass, FVector(8.f, 8.f, 12.f), FLinearColor(0.45f, 0.25f, 0.08f), 6, 4.f);
		// the street in summer (docs/street_life.md): the barrel's three-litre can, the cart's fruit ice on a stick
		Good(TEXT("kvass_can"), K::Drink, L::Pack, FVector(14.f, 14.f, 22.f), FLinearColor(0.74f, 0.76f, 0.8f), 15, 6.f);
		Good(TEXT("fruit_ice"), K::Food, L::Pack, FVector(2.5f, 5.f, 13.f), FLinearColor(0.9f, 0.28f, 0.32f), 12, 2.5f);
		Good(TEXT("tomato_juice"), K::Drink, L::Glass, FVector(6.f, 6.f, 9.f), FLinearColor(0.75f, 0.15f, 0.08f), 10, 3.f);
		Good(TEXT("milk_pyramid"), K::Drink, L::Pack, FVector(9.f, 9.f, 11.f), FLinearColor(0.95f, 0.95f, 0.97f), 16, 4.5f);
		Good(TEXT("condensed_milk"), K::Food, L::Pack, FVector(7.5f, 7.5f, 8.f), FLinearColor(0.85f, 0.9f, 0.95f), 35, 4.f);
		Good(TEXT("cherries"), K::Food, L::Pack, FVector(6.f, 10.f, 14.f), FLinearColor(0.45f, 0.05f, 0.1f), 25, 5.f);
		Good(TEXT("smoked_fish"), K::Food, L::Pack, FVector(3.f, 8.f, 28.f), FLinearColor(0.75f, 0.5f, 0.2f), 45, 4.f);
		Good(TEXT("dried_fish"), K::Food, L::Flat, FVector(1.5f, 8.f, 22.f), FLinearColor(0.7f, 0.6f, 0.4f), 20, 3.f);
		Good(TEXT("hematogen"), K::Food, L::Flat, FVector(1.f, 4.f, 9.f), FLinearColor(0.45f, 0.22f, 0.12f), 9, 2.5f);
		Good(TEXT("ascorbic"), K::Food, L::Pack, FVector(1.8f, 2.f, 7.5f), FLinearColor(0.98f, 0.85f, 0.2f), 5, 1.5f);
		Good(TEXT("soap"), K::Misc, L::Pack, FVector(2.5f, 5.5f, 9.f), FLinearColor(0.95f, 0.7f, 0.75f), 8, 3.f);
		Good(TEXT("wool_ball"), K::Misc, L::Pack, FVector(8.f, 8.f, 8.f), FLinearColor(0.2f, 0.35f, 0.7f), 18, 4.f);
		Good(TEXT("thread_spool"), K::Misc, L::Pack, FVector(3.f, 3.f, 4.5f), FLinearColor(0.75f, 0.1f, 0.1f), 4, 1.5f);
		Good(TEXT("buttons_card"), K::Misc, L::Flat, FVector(0.5f, 6.f, 9.f), FLinearColor(0.9f, 0.88f, 0.8f), 6, 3.f);
		Good(TEXT("handkerchief"), K::Misc, L::Flat, FVector(0.5f, 10.f, 10.f), FLinearColor(0.6f, 0.7f, 0.85f), 7, 4.f);
		Good(TEXT("postcard_set"), K::Misc, L::Flat, FVector(1.f, 10.5f, 15.f), FLinearColor(0.3f, 0.5f, 0.65f), 30, 3.f);
		Good(TEXT("stamp_packet"), K::Misc, L::Flat, FVector(0.3f, 7.f, 10.f), FLinearColor(0.85f, 0.82f, 0.75f), 10, 3.f);
		Good(TEXT("notebook"), K::Misc, L::Flat, FVector(0.6f, 17.f, 21.f), FLinearColor(0.25f, 0.45f, 0.3f), 14, 4.f);
		Good(TEXT("adventure_book"), K::Misc, L::Flat, FVector(2.f, 12.f, 18.f), FLinearColor(0.6f, 0.25f, 0.15f), 45, 4.f);
		Good(TEXT("toy_duck"), K::Misc, L::Pack, FVector(5.f, 6.f, 7.f), FLinearColor(0.95f, 0.8f, 0.15f), 40, 4.f);
		Good(TEXT("spinning_top"), K::Misc, L::Pack, FVector(12.f, 12.f, 14.f), FLinearColor(0.85f, 0.2f, 0.2f), 35, 6.f);
		Good(TEXT("toy_car"), K::Misc, L::Pack, FVector(3.f, 4.f, 9.f), FLinearColor(0.35f, 0.6f, 0.85f), 50, 3.f);
		Good(TEXT("rubber_ball"), K::Misc, L::Pack, FVector(16.f, 16.f, 16.f), FLinearColor(0.85f, 0.15f, 0.1f), 45, 8.f);
		Good(TEXT("shell_box"), K::Misc, L::Pack, FVector(6.f, 8.f, 10.f), FLinearColor(0.9f, 0.85f, 0.75f), 60, 5.f);
		// the weekend fair on the promenade (docs/weekend_fair.md, tools/city/content/x_wfair.json): the tents' sweets, the balloon
		// tent's things and the ticket for a go on the chain swing or the swing boats (ULyudFunfairSubsystem takes it at the gate).
		// The sweets and the toys are held by their stick or string (City/LyudFairGoods: "In the hand"); the toys are hand things
		// (taken in the hand from the diary, carried by ULyudFairToys)
		Good(TEXT("candy_apple"), K::Food, L::Stick, FVector(8.f, 8.f, 22.f), FLinearColor(0.78f, 0.1f, 0.08f), 12, 3.f);
		Good(TEXT("candy_apple_nut"), K::Food, L::Stick, FVector(8.f, 8.f, 22.f), FLinearColor(0.62f, 0.32f, 0.12f), 15, 3.f);
		Good(TEXT("lollipop_rooster"), K::Food, L::Lolly, FVector(6.f, 0.8f, 18.f), FLinearColor(0.9f, 0.25f, 0.1f), 4, 2.f);
		Good(TEXT("sugar_nuts"), K::Food, L::PaperCone, FVector(7.f, 7.f, 14.f), FLinearColor(0.72f, 0.5f, 0.28f), 10, 3.5f);
		Good(TEXT("fair_pryanik"), K::Food, L::Flat, FVector(1.5f, 9.f, 11.f), FLinearColor(0.7f, 0.45f, 0.22f), 9, 4.f);
		Good(TEXT("balloon"), K::Misc, L::Balloon, FVector(28.f, 28.f, 32.f), FLinearColor(0.9f, 0.2f, 0.25f), 6, 2.f);
		Good(TEXT("toy_pinwheel"), K::Misc, L::Pinwheel, FVector(1.5f, 16.f, 34.f), FLinearColor(0.2f, 0.6f, 0.85f), 9, 2.f);
		Good(TEXT("paper_lantern"), K::Misc, L::Lantern, FVector(10.f, 10.f, 14.f), FLinearColor(0.95f, 0.7f, 0.25f), 14, 4.f);
		for (const TCHAR* Toy : { TEXT("balloon"), TEXT("toy_pinwheel"), TEXT("paper_lantern") })
		{
			D.FindByPredicate([Toy](const FLyudItemDef& I) { return I.Id == Toy; })->Slot = ELyudEquipSlot::Hand;
		}
		Good(TEXT("fair_ticket"), K::Misc, L::Flat, FVector(0.1f, 3.f, 6.f), FLinearColor(0.92f, 0.6f, 0.65f), 4, 2.f);
		// the photo studio's goods (docs/interactives_backlog.md "A film camera and the photo album", Private/Photo/LyudPhoto.cpp): the
		// rangefinder «Чайка-3» in its case and a cassette of 36 black-and-white frames (an exposed film is no item: the album keeps it)
		Good(TEXT("camera"), K::Misc, L::Pack, FVector(7.f, 13.5f, 8.5f), FLinearColor(0.08f, 0.07f, 0.07f), 240, 5.f);
		Good(TEXT("photo_film"), K::Misc, L::Pack, FVector(3.4f, 3.4f, 5.2f), FLinearColor(0.16f, 0.3f, 0.42f), 18, 2.f);
		// the allotment behind the commune house (docs/allotment.md, tools/garden/data.py ITEMS): the tools, seeds and seedlings
		// from the hardware shop and the market, and what the bed gives (the sunflower's harvest is the shops' own «seeds»)
		Good(TEXT("spade"), K::Misc, L::Flat, FVector(3.f, 18.f, 40.f), FLinearColor(0.45f, 0.42f, 0.38f), 60, 4.f);
		Good(TEXT("watering_can"), K::Misc, L::Pack, FVector(14.f, 28.f, 26.f), FLinearColor(0.35f, 0.55f, 0.45f), 45, 8.f);
		Good(TEXT("garden_compost"), K::Misc, L::Pack, FVector(10.f, 20.f, 26.f), FLinearColor(0.35f, 0.25f, 0.16f), 15, 7.f);
		Good(TEXT("seeds_radish"), K::Misc, L::Flat, FVector(0.4f, 7.f, 10.f), FLinearColor(0.85f, 0.35f, 0.45f), 5, 3.f);
		Good(TEXT("seeds_dill"), K::Misc, L::Flat, FVector(0.4f, 7.f, 10.f), FLinearColor(0.45f, 0.65f, 0.3f), 4, 3.f);
		Good(TEXT("seeds_sunflower"), K::Misc, L::Flat, FVector(0.4f, 7.f, 10.f), FLinearColor(0.95f, 0.75f, 0.15f), 4, 3.f);
		Good(TEXT("seed_potatoes"), K::Misc, L::Pack, FVector(10.f, 16.f, 22.f), FLinearColor(0.7f, 0.58f, 0.4f), 12, 7.f);
		Good(TEXT("seedling_tomato"), K::Misc, L::Cup, FVector(7.f, 7.f, 12.f), FLinearColor(0.3f, 0.55f, 0.25f), 8, 3.5f);
		Good(TEXT("seedling_strawberry"), K::Misc, L::Cup, FVector(7.f, 7.f, 12.f), FLinearColor(0.3f, 0.55f, 0.25f), 10, 3.5f);
		Good(TEXT("radish"), K::Food, L::Pack, FVector(5.f, 8.f, 12.f), FLinearColor(0.85f, 0.2f, 0.3f), 3, 4.f);
		Good(TEXT("dill"), K::Food, L::Flat, FVector(2.f, 8.f, 20.f), FLinearColor(0.4f, 0.6f, 0.25f), 4, 3.f);
		Good(TEXT("potatoes"), K::Misc, L::Pack, FVector(8.f, 12.f, 18.f), FLinearColor(0.75f, 0.62f, 0.42f), 3, 6.f);
		Good(TEXT("tomatoes"), K::Food, L::Pack, FVector(7.f, 10.f, 14.f), FLinearColor(0.85f, 0.2f, 0.12f), 5, 5.f);
		Good(TEXT("strawberries"), K::Food, L::Cup, FVector(8.f, 8.f, 12.f), FLinearColor(0.85f, 0.12f, 0.18f), 6, 4.f);
		Good(TEXT("jam_strawberry"), K::Food, L::Glass, FVector(8.f, 8.f, 12.f), FLinearColor(0.6f, 0.05f, 0.1f), 40, 4.f);
		// cooked by the hero himself from the bed and the catch (docs/kitchen.md, ULyudKitchen): a bowl or a plate, eaten by hand
		Good(TEXT("dish_ukha"), K::Food, L::Pack, FVector(7.f, 16.f, 16.f), FLinearColor(0.82f, 0.74f, 0.5f), 35, 8.f);
		Good(TEXT("dish_fried_potatoes"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.85f, 0.65f, 0.25f), 25, 8.f);
		Good(TEXT("dish_fried_fish"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.72f, 0.47f, 0.18f), 30, 8.f);
		Good(TEXT("dish_salad"), K::Food, L::Pack, FVector(6.f, 16.f, 16.f), FLinearColor(0.75f, 0.3f, 0.2f), 20, 8.f);
		// the dishes the town teaches (docs/kitchen.md "Recipes the town teaches")
		Good(TEXT("dish_okroshka"), K::Food, L::Pack, FVector(7.f, 14.f, 14.f), FLinearColor(0.9f, 0.86f, 0.78f), 20, 8.f);
		Good(TEXT("dish_fried_smelt"), K::Food, L::Pack, FVector(4.f, 16.f, 16.f), FLinearColor(0.8f, 0.58f, 0.26f), 30, 8.f);
		Good(TEXT("dish_herring_potatoes"), K::Food, L::Pack, FVector(5.f, 18.f, 18.f), FLinearColor(0.75f, 0.68f, 0.55f), 30, 8.f);
		Good(TEXT("dish_draniki"), K::Food, L::Pack, FVector(4.f, 16.f, 16.f), FLinearColor(0.82f, 0.6f, 0.28f), 25, 8.f);
		Good(TEXT("dish_carrot_salad"), K::Food, L::Pack, FVector(5.f, 14.f, 14.f), FLinearColor(0.95f, 0.55f, 0.15f), 15, 8.f);
		// the diner by the lower station (docs/diner.md): ordered over its counter and served on a plate or in a cup there (ALyudDiner,
		// Content/Food/food.json "plated"), eaten with a fork or a spoon or drunk at the counter; the burger in the hand. The looks here are
		// only fallbacks (a burger left in the pocket)
		Good(TEXT("diner_pancakes"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.79f, 0.54f, 0.26f), 35, 8.f);
		Good(TEXT("diner_eggs"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.96f, 0.9f, 0.75f), 40, 8.f);
		Good(TEXT("diner_spaghetti"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.9f, 0.8f, 0.5f), 45, 8.f);
		Good(TEXT("diner_soup"), K::Food, L::Pack, FVector(7.f, 16.f, 16.f), FLinearColor(0.78f, 0.54f, 0.27f), 40, 8.f);
		Good(TEXT("diner_pie"), K::Food, L::Pack, FVector(5.f, 9.f, 11.f), FLinearColor(0.81f, 0.58f, 0.31f), 30, 4.f);
		Good(TEXT("diner_burger"), K::Food, L::Pack, FVector(8.f, 10.f, 10.f), FLinearColor(0.77f, 0.45f, 0.19f), 50, 5.f);
		// the hero's own catch fried by the diner's cook (docs/fishing.md: "cooks_fish" in counters.json), served on a plate
		Good(TEXT("diner_fish"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.72f, 0.47f, 0.18f), 15, 8.f);
		Good(TEXT("diner_tea"), K::Drink, L::Glass, FVector(7.f, 7.f, 10.5f), FLinearColor(0.5f, 0.24f, 0.05f), 10, 3.6f);
		Good(TEXT("diner_kompot"), K::Drink, L::Glass, FVector(7.f, 7.f, 10.5f), FLinearColor(0.43f, 0.1f, 0.16f), 12, 3.6f);
		Good(TEXT("diner_coffee"), K::Drink, L::Cup, FVector(8.5f, 8.5f, 9.5f), FLinearColor(0.95f, 0.94f, 0.9f), 8, 4.25f);
		// the restaurant «Янтарь» (docs/restaurant.md): ordered from the menu card at a table, carried there by the waiter and eaten seated
		// (ALyudRestaurant, Content/Restaurant/menu.json); items only for their names, prices and icons (never in the pocket)
		Good(TEXT("rs_olivier"), K::Food, L::Pack, FVector(5.f, 18.f, 18.f), FLinearColor(0.93f, 0.88f, 0.7f), 45, 9.f);
		Good(TEXT("rs_baltic_fish"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.75f, 0.5f, 0.25f), 90, 9.f);
		Good(TEXT("rs_borscht"), K::Food, L::Pack, FVector(7.f, 18.f, 18.f), FLinearColor(0.6f, 0.1f, 0.12f), 55, 9.f);
		Good(TEXT("rs_ramen"), K::Food, L::Pack, FVector(9.f, 18.f, 18.f), FLinearColor(0.85f, 0.65f, 0.35f), 85, 9.f);
		Good(TEXT("rs_pelmeni"), K::Food, L::Pack, FVector(5.f, 18.f, 18.f), FLinearColor(0.95f, 0.9f, 0.8f), 70, 9.f);
		Good(TEXT("rs_pasta"), K::Food, L::Pack, FVector(5.f, 18.f, 18.f), FLinearColor(0.93f, 0.82f, 0.55f), 75, 9.f);
		Good(TEXT("rs_khachapuri"), K::Food, L::Pack, FVector(5.f, 22.f, 36.f), FLinearColor(0.85f, 0.6f, 0.3f), 80, 11.f);
		Good(TEXT("rs_steak"), K::Food, L::Pack, FVector(5.f, 18.f, 18.f), FLinearColor(0.4f, 0.2f, 0.12f), 150, 9.f);
		Good(TEXT("rs_syrniki"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.85f, 0.6f, 0.3f), 45, 9.f);
		Good(TEXT("rs_medovik"), K::Food, L::Pack, FVector(7.f, 10.f, 12.f), FLinearColor(0.85f, 0.65f, 0.35f), 40, 6.f);
		Good(TEXT("rs_plombir"), K::Food, L::Pack, FVector(12.f, 9.f, 9.f), FLinearColor(0.97f, 0.95f, 0.9f), 30, 4.5f);
		Good(TEXT("rs_coffee"), K::Drink, L::Cup, FVector(7.f, 7.f, 7.f), FLinearColor(0.95f, 0.94f, 0.9f), 20, 3.5f);
		Good(TEXT("rs_mors"), K::Drink, L::Glass, FVector(7.f, 7.f, 11.f), FLinearColor(0.55f, 0.05f, 0.12f), 15, 3.6f);
		Good(TEXT("rs_water"), K::Drink, L::Glass, FVector(7.f, 7.f, 11.f), FLinearColor(0.8f, 0.88f, 0.92f), 0, 3.6f);
		Good(TEXT("rs_bread"), K::Food, L::Pack, FVector(8.f, 14.f, 22.f), FLinearColor(0.55f, 0.35f, 0.2f), 0, 7.f);
		// its daily specials (one a weekday) and the festival menu
		Good(TEXT("rs_solyanka"), K::Food, L::Pack, FVector(7.f, 18.f, 18.f), FLinearColor(0.7f, 0.35f, 0.15f), 65, 9.f);
		Good(TEXT("rs_golubtsy"), K::Food, L::Pack, FVector(6.f, 18.f, 18.f), FLinearColor(0.75f, 0.3f, 0.15f), 70, 9.f);
		Good(TEXT("rs_draniki"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.8f, 0.55f, 0.25f), 50, 9.f);
		Good(TEXT("rs_fried_flounder"), K::Food, L::Pack, FVector(4.f, 18.f, 26.f), FLinearColor(0.7f, 0.5f, 0.25f), 95, 10.f);
		Good(TEXT("rs_shashlik"), K::Food, L::Pack, FVector(5.f, 22.f, 36.f), FLinearColor(0.45f, 0.25f, 0.15f), 120, 11.f);
		Good(TEXT("rs_sushi_set"), K::Food, L::Pack, FVector(5.f, 18.f, 26.f), FLinearColor(0.9f, 0.55f, 0.45f), 110, 10.f);
		Good(TEXT("rs_blini_caviar"), K::Food, L::Pack, FVector(4.f, 18.f, 18.f), FLinearColor(0.85f, 0.45f, 0.2f), 130, 9.f);
		Good(TEXT("rs_tea"), K::Drink, L::Glass, FVector(8.f, 8.f, 11.f), FLinearColor(0.45f, 0.2f, 0.05f), 12, 4.f);
		Good(TEXT("rs_fest_ukha"), K::Food, L::Pack, FVector(8.f, 18.f, 18.f), FLinearColor(0.75f, 0.6f, 0.35f), 70, 9.f);
		Good(TEXT("rs_fest_kulebyaka"), K::Food, L::Pack, FVector(6.f, 10.f, 12.f), FLinearColor(0.8f, 0.55f, 0.3f), 60, 6.f);
		Good(TEXT("rs_fest_sbiten"), K::Drink, L::Glass, FVector(9.f, 8.f, 11.f), FLinearColor(0.75f, 0.45f, 0.1f), 18, 4.f);
		FLyudItemDef Feeder;
		Feeder.Id = TEXT("feeder");
		Feeder.Kind = ELyudItemKind::Place;
		Feeder.Radius = 8.f;
		Feeder.Price = 80;
		D.Add(Feeder);
		// things to wear: the clothes the hero woke up in (blender/hero/build_hero.py), a head lamp and binoculars from the club owner
		auto Wear = [&D](const TCHAR* Id, ELyudEquipSlot Slot)
		{
			FLyudItemDef I;
			I.Id = Id;
			I.Kind = ELyudItemKind::Wear;
			I.Slot = Slot;
			D.Add(I);
		};
		Wear(TEXT("head_lamp"), ELyudEquipSlot::Head);
		Wear(TEXT("binoculars"), ELyudEquipSlot::Neck);
		Wear(TEXT("overshirt"), ELyudEquipSlot::Outer);
		Wear(TEXT("hoodie"), ELyudEquipSlot::Body);
		Wear(TEXT("cargo_trousers"), ELyudEquipSlot::Legs);
		Wear(TEXT("sneakers"), ELyudEquipSlot::Feet);
		// winter play (docs/winter_play.md): skates on the feet (the pond's ice glides under them), the banya's felt hat
		Wear(TEXT("skates"), ELyudEquipSlot::Feet);
		Wear(TEXT("banya_hat"), ELyudEquipSlot::Head);
		// the department store's clothes (docs/look.md, ULyudLook: the outer layer's look, what residents say in the weather)
		Wear(TEXT("wind_jacket"), ELyudEquipSlot::Outer);
		Wear(TEXT("raincoat"), ELyudEquipSlot::Outer);
		Wear(TEXT("winter_coat"), ELyudEquipSlot::Outer);
		Wear(TEXT("cap"), ELyudEquipSlot::Head);
		// the yacht school's life jacket (docs/yacht_school.md): taken from the rail in the changing room, worn over everything
		// (a slot of its own: the coat stays on under it, and what residents say about the hero's clothes does not change)
		Wear(TEXT("life_jacket"), ELyudEquipSlot::Vest);
		// fishing (docs/fishing.md): the rods (taken in the hand), their baits (a bait taken in the hand goes on the rig; each unit is
		// one on the hook), the spoon (cast and wound in, lost only with the line), and every fish one can catch (fish_<species>)
		FLyudItemDef Rod;
		Rod.Id = TEXT("fishing_rod");
		Rod.Slot = ELyudEquipSlot::Hand;
		Rod.Look = ELyudItemLook::Pack;
		Rod.Size = FVector(3.f, 3.f, 40.f);
		Rod.Tint = FLinearColor(0.05f, 0.11f, 0.07f);
		Rod.Price = 90;
		Rod.Radius = 1.3f;
		D.Add(Rod);
		// kites (docs/kites.md): taken in the hand they come out on the reel (ULyudKiteFlying); the toy shops sell them, rolled up
		FLyudItemDef KiteD;
		KiteD.Id = TEXT("kite_diamond");
		KiteD.Slot = ELyudEquipSlot::Hand;
		KiteD.Look = ELyudItemLook::Pack;
		KiteD.Size = FVector(4.f, 4.f, 60.f);
		KiteD.Tint = FLinearColor(0.85f, 0.18f, 0.12f);
		KiteD.Price = 150;
		KiteD.Radius = 2.f;
		D.Add(KiteD);
		FLyudItemDef KiteB = KiteD;
		KiteB.Id = TEXT("kite_box");
		KiteB.Size = FVector(6.f, 6.f, 70.f);
		KiteB.Tint = FLinearColor(0.12f, 0.35f, 0.75f);
		KiteB.Price = 280;
		KiteB.Radius = 3.f;
		D.Add(KiteB);
		// a delta for light air, a two-line stunt kite (two handles, no reel), a dragon with a long tail: the same rolled pack
		FLyudItemDef KiteL = KiteD;
		KiteL.Id = TEXT("kite_delta");
		KiteL.Size = FVector(4.f, 4.f, 75.f);
		KiteL.Tint = FLinearColor(0.95f, 0.62f, 0.10f);
		KiteL.Price = 220;
		D.Add(KiteL);
		FLyudItemDef KiteS = KiteD;
		KiteS.Id = TEXT("kite_stunt");
		KiteS.Size = FVector(5.f, 5.f, 85.f);
		KiteS.Tint = FLinearColor(0.10f, 0.55f, 0.50f);
		KiteS.Price = 520;
		KiteS.Radius = 2.5f;
		D.Add(KiteS);
		FLyudItemDef KiteG = KiteD;
		KiteG.Id = TEXT("kite_dragon");
		KiteG.Size = FVector(7.f, 7.f, 55.f);
		KiteG.Tint = FLinearColor(0.70f, 0.10f, 0.16f);
		KiteG.Price = 640;
		KiteG.Radius = 3.5f;
		D.Add(KiteG);
		// the shop's better rods: a carbon spinning rod with a braided line, a thick sea bottom rod with a 100 g lead
		FLyudItemDef Spin = Rod;
		Spin.Id = TEXT("rod_spinning");
		Spin.Tint = FLinearColor(0.07f, 0.09f, 0.13f);
		Spin.Price = 220;
		D.Add(Spin);
		FLyudItemDef Sea = Rod;
		Sea.Id = TEXT("rod_sea");
		Sea.Size = FVector(4.f, 4.f, 45.f);
		Sea.Tint = FLinearColor(0.62f, 0.55f, 0.32f);
		Sea.Price = 380;
		Sea.Radius = 2.f;
		D.Add(Sea);
		auto Bait = [&D](const TCHAR* Id, FVector Size, FLinearColor Tint, int32 Price)
		{
			FLyudItemDef I;
			I.Id = Id;
			I.Slot = ELyudEquipSlot::Hand;
			I.Look = ELyudItemLook::Pack;
			I.Size = Size;
			I.Tint = Tint;
			I.Price = Price;
			I.Radius = 3.f;
			D.Add(I);
		};
		Bait(TEXT("bait_worm"), FVector(7.f, 7.f, 4.f), FLinearColor(0.45f, 0.3f, 0.2f), 2);
		Bait(TEXT("bait_maggot"), FVector(6.f, 6.f, 4.f), FLinearColor(0.85f, 0.8f, 0.65f), 1);
		Bait(TEXT("lure_spoon"), FVector(0.4f, 2.5f, 7.f), FLinearColor(0.8f, 0.8f, 0.82f), 45);
		Bait(TEXT("bait_shrimp"), FVector(7.f, 7.f, 4.f), FLinearColor(0.85f, 0.55f, 0.45f), 3);
		Bait(TEXT("bait_dough"), FVector(6.f, 6.f, 4.f), FLinearColor(0.92f, 0.86f, 0.7f), 1);
		Bait(TEXT("lure_wobbler"), FVector(1.5f, 2.f, 9.f), FLinearColor(0.3f, 0.45f, 0.75f), 70);
		for (int32 F = 0; F < LyudFishing::NumCatchable(); F++)
		{
			const LyudFishing::FCatchable& C = LyudFishing::Catchable(F);
			FLyudItemDef I;
			I.Id = FName(ANSI_TO_TCHAR(LyudFishing::ItemOf(C.Id).c_str()));
			I.Radius = FMath::Max(1.f, C.Length * 100.f / 6.f);
			I.Price = LyudFishing::PriceOf(F, C.K * FMath::Cube(C.Length * 100.f) / 100.f);
			D.Add(I);
		}
		// finds: what the crows, jackdaws and jays drop, hide or bring the player (UCorvidLifeSubsystem, docs/corvids.md)
		for (const TCHAR* Find : { TEXT("find_pinecone"), TEXT("find_bottlecap"), TEXT("find_foil"), TEXT("find_ring"),
			TEXT("find_button"), TEXT("find_coin"), TEXT("find_key"), TEXT("find_seaglass") })
		{
			FLyudItemDef I;
			I.Id = Find;
			I.Radius = 1.5f;
			D.Add(I);
		}
		// the edible finds are a bird's feed: held in the hand, offered on the palm (F) or thrown down (G), one find a handful
		// (who likes them: Content/BirdsData/feeds.json; a gift of a few, so feeding stays as it was, docs/bird_taming.md)
		for (const TCHAR* FindFeed : { TEXT("find_acorn"), TEXT("find_hazelnut"), TEXT("find_walnut"), TEXT("find_mussel") })
		{
			FLyudItemDef I;
			I.Id = FindFeed;
			I.Kind = ELyudItemKind::Feed;
			I.Slot = ELyudEquipSlot::Hand;
			I.Radius = 1.5f;
			D.Add(I);
		}
		return D;
	}
}

const TArray<FLyudItemDef>& ULyudInventory::AllDefs()
{
	static const TArray<FLyudItemDef> Defs = MakeDefs();
	return Defs;
}

FText ULyudInventory::ItemName(FName Id)
{
	return LyudText::Get(FString::Printf(TEXT("item.%s.name"), *Id.ToString()));
}

FText ULyudInventory::ItemDescription(FName Id)
{
	return LyudText::Get(FString::Printf(TEXT("item.%s.desc"), *Id.ToString()));
}

const FLyudItemDef* ULyudInventory::FindDef(FName Id)
{
	// by id in a map made once with the table (~250 items; asked every frame by the food, the feeder, the hand-held things,
	// SlotOf for each worn thing): the first of a duplicated id wins, as the walk over the table had it
	static const TMap<FName, int32> Index = []()
	{
		TMap<FName, int32> Out;
		const TArray<FLyudItemDef>& Defs = AllDefs();
		for (int32 I = 0; I < Defs.Num(); ++I)
		{
			if (!Out.Contains(Defs[I].Id))
			{
				Out.Add(Defs[I].Id, I);
			}
		}
		return Out;
	}();
	const int32* I = Index.Find(Id);
	return I ? &AllDefs()[*I] : nullptr;
}

// ------------------------------------------------------------------ the pocket

ULyudInventory* ULyudInventory::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<ULyudInventory>() : nullptr;
}

void ULyudInventory::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULyudSaveSubsystem* Saves = Collection.InitializeDependency<ULyudSaveSubsystem>())
	{
		Saves->RegisterSaveObject(TEXT("Inventory"), this);
	}
	Reset();
}

namespace
{
	// for trying the birds right away (Dima, 2026-10-25), until feed is sold in the game proper: a new game starts with a
	// bag of feed in the hand. 0 = start with empty pockets.
	TAutoConsoleVariable<int32> CVarStartFeed(TEXT("lyud.StartFeed"), 5,
		TEXT("Handfuls of bird feed in the hero's hand when a game starts (a testing aid; 0 = none)."));
}

void ULyudInventory::Reset()
{
	Counts.Reset();
	Rubles = 100;
	Equipped = NAME_None;
	Worn.Reset();
	Started.Reset();
	for (const TCHAR* Clothes : { TEXT("overshirt"), TEXT("hoodie"), TEXT("cargo_trousers"), TEXT("sneakers") })
	{
		Counts.Add(Clothes, 1);
		Worn.Add(Clothes);
	}
	if (const int32 Feed = CVarStartFeed.GetValueOnGameThread(); Feed > 0)
	{
		Counts.Add(TEXT("bird_feed"), Feed);
		Equipped = TEXT("bird_feed");
	}
	OnChanged.Broadcast();
}

void ULyudInventory::Add(FName Id, int32 N, bool bReport)
{
	if (N > 0)
	{
		Counts.FindOrAdd(Id) += N;
		OnChanged.Broadcast();
		OnAdded.Broadcast(Id, N);
		if (bReport)
		{
			ULyudQuests::Notify(this, TEXT("get"), Id.ToString(), N);
		}
	}
}

bool ULyudInventory::Remove(FName Id, int32 N, bool bReport)
{
	int32* C = Counts.Find(Id);
	if (!C || *C < N)
	{
		return false;
	}
	*C -= N;
	if (*C <= 0)
	{
		Counts.Remove(Id);
		Started.Remove(Id);
		if (Equipped == Id)
		{
			Equipped = NAME_None;
		}
		Worn.Remove(Id);
	}
	OnChanged.Broadcast();
	if (bReport)
	{
		ULyudQuests::Notify(this, TEXT("use"), Id.ToString(), N);
	}
	return true;
}

int32 ULyudInventory::Count(FName Id) const
{
	const int32* C = Counts.Find(Id);
	return C ? *C : 0;
}

bool ULyudInventory::Spend(int32 Amount)
{
	if (Amount > Rubles)
	{
		return false;
	}
	Rubles -= Amount;
	OnChanged.Broadcast();
	return true;
}

void ULyudInventory::Equip(FName Id)
{
	const FName New = Id.IsNone() || Count(Id) > 0 ? Id : FName();
	if (New != Equipped)
	{
		// one thing in the hand for another (not out of an empty hand, not put away): the hand goes down and up with it
		if (!New.IsNone() && !EquippedItem().IsNone())
		{
			++HandSwapCount;
		}
		Equipped = New;
		OnChanged.Broadcast();
		if (!New.IsNone())
		{
			ULyudQuests::Notify(this, TEXT("wear"), New.ToString());
		}
	}
}

ELyudEquipSlot ULyudInventory::SlotOf(FName Id)
{
	const FLyudItemDef* D = FindDef(Id);
	return D ? D->Slot : ELyudEquipSlot::None;
}

const TArray<ELyudEquipSlot>& ULyudInventory::Slots()
{
	static const TArray<ELyudEquipSlot> All = { ELyudEquipSlot::Head, ELyudEquipSlot::Neck, ELyudEquipSlot::Vest, ELyudEquipSlot::Outer, ELyudEquipSlot::Body,
		ELyudEquipSlot::Legs, ELyudEquipSlot::Feet, ELyudEquipSlot::Hand };
	return All;
}

FText ULyudInventory::SlotName(ELyudEquipSlot Slot)
{
	static const TCHAR* Keys[] = { TEXT("none"), TEXT("head"), TEXT("neck"), TEXT("outer"), TEXT("body"), TEXT("legs"), TEXT("feet"), TEXT("hand"), TEXT("vest") };
	return LyudText::Get(FString(TEXT("ui.slot.")) + Keys[(int32)Slot]);
}

FName ULyudInventory::InSlot(ELyudEquipSlot Slot) const
{
	if (Slot == ELyudEquipSlot::Hand)
	{
		return EquippedItem();
	}
	for (const FName& W : Worn)
	{
		if (SlotOf(W) == Slot && Count(W) > 0)
		{
			return W;
		}
	}
	return FName();
}

bool ULyudInventory::Wear(FName Id)
{
	const ELyudEquipSlot Slot = SlotOf(Id);
	if (Slot == ELyudEquipSlot::None || Count(Id) < 1)
	{
		return false;
	}
	if (Slot == ELyudEquipSlot::Hand)
	{
		Equip(Id);
		return true;
	}
	if (Worn.Contains(Id))
	{
		return true;
	}
	Worn.RemoveAll([Slot](const FName& W) { return SlotOf(W) == Slot; });
	Worn.Add(Id);
	OnChanged.Broadcast();
	ULyudQuests::Notify(this, TEXT("wear"), Id.ToString());
	return true;
}

void ULyudInventory::TakeOff(ELyudEquipSlot Slot)
{
	if (Slot == ELyudEquipSlot::Hand)
	{
		Equip(FName());
		return;
	}
	if (Worn.RemoveAll([Slot](const FName& W) { return SlotOf(W) == Slot; }) > 0)
	{
		OnChanged.Broadcast();
	}
}

void ULyudInventory::Earn(int32 Amount)
{
	Rubles += Amount;
	OnChanged.Broadcast();
}

TArray<TPair<FName, int32>> ULyudInventory::Held() const
{
	TArray<TPair<FName, int32>> Out;
	for (const FLyudItemDef& D : AllDefs())
	{
		if (const int32 C = Count(D.Id))
		{
			Out.Add({ D.Id, C });
		}
	}
	// items from outside the table (a later system) still show up
	for (const TPair<FName, int32>& P : Counts)
	{
		if (!FindDef(P.Key))
		{
			Out.Add(P);
		}
	}
	return Out;
}

// ------------------------------------------------------------------ the screen

// named: unity builds merge the anonymous namespaces of neighbouring files
namespace LyudPromptLook
{
	/** A key's name as prompts begin with it: capitals, digits and / + (E, F10, W/S, LMB), or a word of the language's
	 *  own list (ui.prompt.key_words: ЛКМ, Пробел, Shift, 左クリック...). */
	bool IsKeyToken(const FString& Token)
	{
		if (Token.IsEmpty() || Token.Len() > 10)
		{
			return false;
		}
		bool bAsciiKey = Token.Len() <= 7;
		for (const TCHAR C : Token)
		{
			if (!((C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('/') || C == TEXT('+')))
			{
				bAsciiKey = false;
				break;
			}
		}
		if (bAsciiKey)
		{
			return true;
		}
		// the list per language, split once per language
		static const FString* ListLanguage = nullptr;
		static TArray<FString> Words;
		const FString* Lang = &LyudText::Language();
		if (Lang != ListLanguage)
		{
			ListLanguage = Lang;
			Words.Reset();
			LyudText::Get(TEXT("ui.prompt.key_words")).ToString().ParseIntoArray(Words, TEXT("|"));
		}
		return Words.Contains(Token);
	}

	/** "E — взять" -> "E", "взять"; "E：取る" -> "E", "取る"; false when the line does not begin with a key. */
	bool SplitKey(const FString& Line, FString& OutKey, FString& OutRest)
	{
		static const FString Dash(TEXT(" \u2014 "));
		static const FString Colon(TEXT("\uFF1A"));
		int32 At = Line.Find(Dash, ESearchCase::CaseSensitive);
		int32 SepLen = Dash.Len();
		const int32 AtColon = Line.Find(Colon, ESearchCase::CaseSensitive);
		if (AtColon != INDEX_NONE && (At == INDEX_NONE || AtColon < At))
		{
			At = AtColon;
			SepLen = Colon.Len();
		}
		if (At <= 0 || At > 10)
		{
			return false;
		}
		const FString Token = Line.Left(At);
		if (!IsKeyToken(Token))
		{
			return false;
		}
		OutKey = Token;
		OutRest = Line.Mid(At + SepLen);
		return !OutRest.IsEmpty();
	}
}

/** The line under the crosshair for what is in reach: its key as a keycap, the words beside it, on the HUD's dark
 *  rounded plate; it fades in and out (0.12 s) instead of popping, and stays in the viewport collapsed between uses. */
class SLyudPrompt : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudPrompt) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		SetVisibility(EVisibility::HitTestInvisible);
		SetRenderOpacity(0.f);
		ChildSlot
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 120.f))
			[
				SNew(SBorder)
				.BorderImage(LyudUI::HudBrush())
				.Padding(FMargin(14.f, 8.f, 18.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
					[
						SAssignNew(KeyCap, SBorder)
						.BorderImage(LyudUI::KeyCapBrush())
						.Padding(FMargin(8.f, 1.f, 8.f, 2.f))
						.Visibility(EVisibility::Collapsed)
						[
							SAssignNew(KeyLabel, STextBlock).Font(LyudUI::Font(16, "Bold")).ColorAndOpacity(LyudUI::Text)
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SAssignNew(Label, STextBlock).Font(LyudUI::Font(19)).ColorAndOpacity(LyudUI::Bright)
						.ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.5f))
						.WrapTextAt(1000.f)
					]
				]
			]
		];
	}

	void SetText(const FText& T)
	{
		// Many prompts are handed over again every frame while the hero stands in reach, each time a freshly built FText:
		// keep the current one when the words are the same, so the label is not re-measured and re-laid out every frame.
		const FString& Line = T.ToString();
		if (!Line.Equals(Shown, ESearchCase::CaseSensitive))
		{
			Shown = Line;
			FString Key, Rest;
			if (LyudPromptLook::SplitKey(Line, Key, Rest))
			{
				KeyLabel->SetText(FText::FromString(Key));
				KeyCap->SetVisibility(EVisibility::Visible);
				Label->SetText(FText::FromString(Rest));
			}
			else
			{
				KeyCap->SetVisibility(EVisibility::Collapsed);
				Label->SetText(T);
			}
		}
		FadeTo(true);
	}

	/** Fades the line out; it collapses once gone. */
	void Hide()
	{
		FadeTo(false);
	}

private:
	void FadeTo(bool bOn)
	{
		if (bOn)
		{
			SetVisibility(EVisibility::HitTestInvisible);
		}
		if (bWanted == bOn && (FadeTimer.IsValid() || Amount == (bOn ? 1.f : 0.f)))
		{
			return;
		}
		bWanted = bOn;
		if (!FadeTimer.IsValid())
		{
			FadeTimer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SLyudPrompt::StepFade));
		}
	}

	EActiveTimerReturnType StepFade(double, float InDeltaTime)
	{
		Amount = FMath::Clamp(Amount + (bWanted ? 1.f : -1.f) * InDeltaTime / 0.12f, 0.f, 1.f);
		SetRenderOpacity(Amount * Amount * (3.f - 2.f * Amount));
		const bool bDone = Amount == (bWanted ? 1.f : 0.f);
		if (!bDone)
		{
			return EActiveTimerReturnType::Continue;
		}
		if (!bWanted)
		{
			SetVisibility(EVisibility::Collapsed);
			// the next prompt is laid out afresh, even when its words are the ones shown last
			Shown.Reset();
		}
		FadeTimer.Reset();
		return EActiveTimerReturnType::Stop;
	}

	TSharedPtr<STextBlock> Label;
	TSharedPtr<STextBlock> KeyLabel;
	TSharedPtr<SBorder> KeyCap;
	TWeakPtr<FActiveTimerHandle> FadeTimer;
	FString Shown;
	float Amount = 0.f;
	bool bWanted = false;
};

/** A trader's screen: the goods with their icons, price and a buy button; the hero's money on top.
    The goods scroll (wheel anywhere on the screen, arrows/W S/d-pad move the selection, Enter/A buys it);
    the screen eats clicks and the wheel so nothing behind it reacts. */
class SLyudShop : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLyudShop) {}
		SLATE_ARGUMENT(ULyudInventoryUI*, Owner)
		SLATE_ARGUMENT(ULyudInventory*, Inventory)
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(TArray<FLyudShopGood>, Goods)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Owner = InArgs._Owner;
		Inventory = InArgs._Inventory;
		Title = InArgs._Title;
		Goods = InArgs._Goods;
		const FSlateFontInfo Body = LyudUI::Font(18);
		const FSlateFontInfo Small = LyudUI::Font(14);
		ChildSlot
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SLyudFade).Duration(LyudFadeTime::In).Offset(FVector2f(0.f, LyudFadeTime::Rise))
				[
					SNew(SBorder)
					.BorderImage(LyudUI::PanelBrush())
					.Padding(FMargin(28.f, 24.f))
					[
						SNew(SBox).WidthOverride(700.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f)[SNew(STextBlock).Font(LyudUI::Font(26, "Bold")).ColorAndOpacity(LyudUI::Bright).AutoWrapText(true).Text(Title)]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(STextBlock).Font(Body).ColorAndOpacity(LyudUI::Text)
									.Text_Lambda([this]
									{
										// asked every frame: formatted only when the sum changes
										const ULyudInventory* Inv = Inventory.Get();
										const int32 Sum = Inv ? Inv->Rubles : 0;
										if (Sum != MoneyShown)
										{
											MoneyShown = Sum;
											MoneyText = LyudText::Get(TEXT("ui.inventory.money"), { FStringFormatArg(Sum) });
										}
										return MoneyText;
									})
								]
							]
							// the list is as tall as the screen allows (header and footer take ~260 px of it)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SBox).MaxDesiredHeight_Lambda([this] { return FMath::Max(200.f, ViewHeight - 300.f); })
								[
									SAssignNew(Scroll, SScrollBox).ScrollBarAlwaysVisible(false).AnimateWheelScrolling(true)
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
							[
								SNew(STextBlock).Font(Body).ColorAndOpacity(LyudUI::Good).AutoWrapText(true).Text_Lambda([this] { return Status; })
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
							[
								SNew(STextBlock).Font(Small).ColorAndOpacity(LyudUI::Dim).AutoWrapText(true)
								.Text(FText::FromString(LyudText::Get(TEXT("ui.shop.keys")).ToString() + TEXT("   ") + LyudText::Get(TEXT("ui.shop.close")).ToString()))
							]
						]
					]
				]
			]
		];
		Rebuild();
	}

	/** The pocket changed: the rows are refilled once at this screen's next tick (a purchase changes it two or three
	 *  times in a row: the money, the thing, the diner taking the dish back out), not inside the click that bought. */
	void MarkDirty() { bRowsDirty = true; }

	/** Refills the rows (money or stock changed); the scroll position and selection stay. */
	void Rebuild()
	{
		ULyudInventory* Inv = Inventory.Get();
		ULyudInventoryUI* UI = Owner.Get();
		if (!Inv || !UI || !Scroll)
		{
			return;
		}
		const FSlateFontInfo Body = LyudUI::Font(18);
		const FSlateFontInfo Small = LyudUI::Font(14);
		Scroll->ClearChildren();
		Rows.Reset();
		for (int32 GoodIndex = 0; GoodIndex < Goods.Num(); ++GoodIndex)
		{
			const FLyudShopGood G = Goods[GoodIndex];
			const bool bCanPay = Inv->Rubles >= G.Price;
			TSharedRef<SBorder> Row = SNew(SBorder)
				// the chosen row framed in lamp light (LyudUI's cells, as in the other lists)
				.BorderImage_Lambda([this, GoodIndex] { return LyudUI::CellBrush(GoodIndex == Selected); })
				.OnMouseButtonDown_Lambda([this, GoodIndex](const FGeometry&, const FPointerEvent&)
				{
					Selected = GoodIndex;
					return FReply::Handled();
				})
				.Padding(10.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(72.f).HeightOverride(72.f)[SNew(SImage).Image(UI->IconBrush(G.Item))]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(14, 0)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(LyudUI::Font(19, "Bold")).ColorAndOpacity(LyudUI::Bright).AutoWrapText(true)
							.Text(G.Count > 1 ? FText::FromString(ULyudInventory::ItemName(G.Item).ToString() + TEXT("  ") + LyudText::Get(TEXT("ui.shop.count"), { FStringFormatArg(G.Count) }).ToString())
							                  : ULyudInventory::ItemName(G.Item))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(Small).AutoWrapText(true).ColorAndOpacity(LyudUI::Body).Text(ULyudInventory::ItemDescription(G.Item))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
					[
						SNew(STextBlock).Font(Body).ColorAndOpacity(bCanPay ? LyudUI::Text : LyudUI::Bad)
						.Text(LyudText::Get(TEXT("ui.shop.price"), { FStringFormatArg(G.Price) }))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						// not focusable: keyboard focus stays with the game so the arrows and Enter reach ULyudInventoryUI::Tick
						SNew(SButton).ButtonStyle(&LyudUI::Button()).IsEnabled(bCanPay).IsFocusable(false)
						.OnClicked_Lambda([this, GoodIndex]()
						{
							Selected = GoodIndex;
							Buy();
							return FReply::Handled();
						})
						[
							SNew(STextBlock).Font(Body).ColorAndOpacity(bCanPay ? LyudUI::Text : LyudUI::Faint).Text(LyudText::Get(TEXT("ui.shop.buy")))
						]
					]
				];
			Rows.Add(Row);
			Scroll->AddSlot().Padding(0, 0, 0, 8)[Row];
		}
		Selected = Goods.Num() > 0 ? FMath::Clamp(Selected, 0, Goods.Num() - 1) : -1;
	}

	void Buy()
	{
		ULyudInventoryUI* U = Owner.Get();
		if (!Goods.IsValidIndex(Selected) || !U)
		{
			return;
		}
		const FName Item = Goods[Selected].Item;
		// a purchase fires the pocket's OnChanged, which marks the rows to be refilled (MarkDirty)
		Status = U->BuyShopGood(Selected) ? LyudText::Get(TEXT("ui.shop.bought"), { FStringFormatArg(ULyudInventory::ItemName(Item).ToString()) })
		                                  : LyudText::Get(TEXT("ui.shop.nomoney"));
	}

	/** Moves the selection by Delta rows and brings it into view. */
	void Select(int32 Delta)
	{
		if (Goods.Num() == 0)
		{
			return;
		}
		Selected = FMath::Clamp(Selected + Delta, 0, Goods.Num() - 1);
		StickToEnd = 0.f;
		if (!Scroll)
		{
			return;
		}
		// the ends snap all the way (a row can grow when its text wraps, IntoView then stops a little short)
		if (Selected == Goods.Num() - 1)
		{
			Scroll->ScrollToEnd();
			StickToEnd = 0.5f;
		}
		else if (Selected == 0)
		{
			Scroll->ScrollToStart();
		}
		else if (Rows.IsValidIndex(Selected))
		{
			Scroll->ScrollDescendantIntoView(Rows[Selected], true, EDescendantScrollDestination::IntoView);
		}
	}

	/** Scrolls the list by Notches wheel steps (wheel over the screen but outside the list, or a test). */
	void ScrollBy(float Notches)
	{
		StickToEnd = 0.f;
		if (Scroll)
		{
			Scroll->SetScrollOffset(FMath::Clamp(Scroll->GetScrollOffset() - Notches * 96.f, 0.f, Scroll->GetScrollOffsetOfEnd()));
		}
	}

	int32 GetSelected() const { return Selected; }
	float GetScrollOffset() const { return Scroll ? Scroll->GetScrollOffset() : 0.f; }
	float GetScrollEnd() const { return Scroll ? Scroll->GetScrollOffsetOfEnd() : 0.f; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
		ViewHeight = AllottedGeometry.GetLocalSize().Y;
		if (bRowsDirty)
		{
			bRowsDirty = false;
			Rebuild();
		}
		// the end moves for a few frames while the rows' wrapped text settles: stay on it
		if (StickToEnd > 0.f && Scroll)
		{
			StickToEnd -= InDeltaTime;
			Scroll->ScrollToEnd();
		}
	}

	// the list's own SScrollBox takes the wheel over it; anywhere else on the screen it scrolls the list too
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& E) override
	{
		ScrollBy(E.GetWheelDelta());
		return FReply::Handled();
	}

	// clicks around the window stay here (no hand reaching, no food bitten behind the trade screen)
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

private:
	TWeakObjectPtr<ULyudInventoryUI> Owner;
	TWeakObjectPtr<ULyudInventory> Inventory;
	FText Title;
	TArray<FLyudShopGood> Goods;
	FText Status;
	TSharedPtr<SScrollBox> Scroll;
	TArray<TSharedRef<SWidget>> Rows;
	int32 Selected = 0;
	float ViewHeight = 1080.f;
	float StickToEnd = 0.f;
	bool bRowsDirty = false;
	FText MoneyText;
	int32 MoneyShown = MIN_int32;
};

ULyudInventoryUI* ULyudInventoryUI::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<ULyudInventoryUI>() : nullptr;
}

void ULyudInventoryUI::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LyudText::Reload();
	// every level start is a new game unless a load restores the pocket right after
	if (ULyudInventory* Inv = ULyudInventory::Get(&InWorld))
	{
		Inv->Reset();
	}
}

void ULyudInventoryUI::Deinitialize()
{
	CloseShop(true);
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Prompt)
		{
			Viewport->RemoveViewportWidgetContent(Prompt.ToSharedRef());
		}
	}
	Prompt.Reset();
	Super::Deinitialize();
}

bool ULyudInventoryUI::IsOpen() const
{
	const ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this);
	return bShop || ExternalScreen.IsValid() || (GameScreen && GameScreen->IsOpen());
}

void ULyudInventoryUI::SetExternalScreen(const UObject* Key)
{
	if (!Key && ExternalScreen.IsValid())
	{
		ShopClosedFrame = GFrameCounter;
	}
	ExternalScreen = Key;
}

bool ULyudInventoryUI::CanOpen(bool bNeedHero) const
{
	const UWorld* World = GetWorld();
	if (!World || IsOpen() || bUsing || ShopClosedFrame == GFrameCounter)
	{
		return false;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn);
	if (!Pawn || (bNeedHero && (!Hero || Hero->IsHidden())) || UGameplayStatics::IsGamePaused(World))
	{
		return false;
	}
	if (const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>(); Menu && Menu->IsOpen())
	{
		return false;
	}
	const UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
	return !(Reach && Reach->IsBusy());
}

void ULyudInventoryUI::Tick(float)
{
	UWorld* World = GetWorld();
	// a line whose owner was destroyed without taking it away (an actor streamed out, a level's offer gone with the hero
	// standing at it) stayed on the screen until some other offer happened to take the slot: it goes now
	if (Prompt && PromptKey.IsStale())
	{
		SetPrompt(nullptr, FText::GetEmpty());
	}
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		return;
	}
	// Tab / I / J / M for the game screen are read by ULyudGameScreen
	if (bShop && ShopOpenedFrame != GFrameCounter)
	{
		const bool bToggle = PC->WasInputKeyJustPressed(EKeys::Tab) || PC->WasInputKeyJustPressed(EKeys::I);
		const ULyudGameMenuSubsystem* Menu = World->GetSubsystem<ULyudGameMenuSubsystem>();
		if (bToggle || PC->WasInputKeyJustPressed(EKeys::T) || LyudLeave::Pressed(PC)
			|| PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right) || (Menu && Menu->IsOpen()))
		{
			CloseShop();
		}
		else if (const TSharedPtr<SLyudShop> ShopNow = Shop)
		{
			// held here: a purchase by key tells the pocket's and the shop's listeners, and one closing the screen from
			// there would free it under Buy()
			// the screen leaves keyboard focus with the game (GameAndUI), so the keys are read here
			auto Pressed = [PC](std::initializer_list<FKey> Keys)
			{
				for (const FKey& K : Keys)
				{
					if (PC->WasInputKeyJustPressed(K))
					{
						return true;
					}
				}
				return false;
			};
			const int32 Step = (Pressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }) ? 1 : 0)
				- (Pressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }) ? 1 : 0)
				+ (Pressed({ EKeys::PageDown }) ? 5 : 0) - (Pressed({ EKeys::PageUp }) ? 5 : 0);
			if (Step != 0)
			{
				ShopNow->Select(Step);
			}
			// the wheel outside the window reaches the game, not Slate
			const float Wheel = (PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1.f : 0.f) - (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1.f : 0.f);
			if (Wheel != 0.f)
			{
				ShopNow->ScrollBy(Wheel);
			}
			if (Pressed({ EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom }))
			{
				ShopNow->Buy();
			}
		}
	}
	if (bUsing)
	{
		const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		const UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
		bUsing = Reach && Reach->IsBusy();
	}
	TickDrink(PC);
}

int32 ULyudInventoryUI::SwallowsDue(float Level)
{
	return FMath::Clamp(FMath::FloorToInt((1.f - Level) * 4.f - 0.2f) + 1, 0, 4);
}

void ULyudInventoryUI::OnSip(float Left)
{
	DrinkLeft = Left;
	// four swallows over the drink, the first a moment after the bottle tips (one-shots of the food's own pool, at the lips)
	const int32 Due = SwallowsDue(Left);
	if (Due <= Gulps)
	{
		return;
	}
	Gulps = Due;
	// the pocket knows the level at every swallow, not only when the bottle is put back: a game saved with it at the lips
	// loaded it as it was before the drink (the food's bites do the same, ULyudFoodSubsystem)
	if (ULyudInventory* Pocket = ULyudInventory::Get(this); Pocket && !DrinkId.IsNone() && Pocket->Count(DrinkId) > 0 && Left > 0.f && Left < 0.999f)
	{
		Pocket->Started.Add(DrinkId, Left);
	}
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (ULyudSoundscapeSubsystem* Sound = Hero ? ULyudSoundscapeSubsystem::Get(this) : nullptr)
	{
		Sound->PlayEffect(TEXT("food_swallow"), Hero->EyeLocation() - FVector(0.f, 0.f, 9.f), 0.45f);
	}
}

bool ULyudInventoryUI::CanPutDrinkDown() const
{
	const AHeroCharacter* Hero = bDrinking ? Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)) : nullptr;
	const UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
	return Reach && Reach->CanCutShort();
}

void ULyudInventoryUI::TickDrink(APlayerController* PC)
{
	AHeroCharacter* Hero = bDrinking ? Cast<AHeroCharacter>(PC->GetPawn()) : nullptr;
	UHeroReachComponent* Reach = Hero ? Hero->FindReach() : nullptr;
	if (bDrinking && (!bUsing || !Reach || Reach->WasCut()))
	{
		// done, or on its way down: the line goes (it was ours only if nobody else's covered it)
		bDrinking = bUsing && Reach && Reach->IsBusy();
		if (bDrinkLine)
		{
			if (GetPromptOwner() == this)
			{
				SetPrompt(this, FText::GetEmpty());
			}
			bDrinkLine = false;
		}
		return;
	}
	if (!bDrinking)
	{
		return;
	}
	// Tab or Esc puts the bottle down (the screen does not open over a reach; the menu opening cuts it too); on a pad its
	// View button (the diary's Tab there) or B, as the screens it would have opened are shut with them
	const ULyudGameMenuSubsystem* Menu = GetWorld()->GetSubsystem<ULyudGameMenuSubsystem>();
	if (PC->WasInputKeyJustPressed(EKeys::Tab) || LyudLeave::Pressed(PC) || PC->WasInputKeyJustPressed(EKeys::Gamepad_Special_Left)
		|| PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right) || (Menu && Menu->IsOpen()))
	{
		Reach->CutShort();
		return;
	}
	// the prompt rule: taken when it first comes, again only once the slot is free, rewritten after a language switch if ours
	const UObject* Owner = GetPromptOwner();
	if (!bDrinkLine || !Owner || (Owner == this && DrinkLineLang != LyudText::Language()))
	{
		if (!Owner || Owner == this)
		{
			SetPrompt(this, LyudText::Get(TEXT("ui.inventory.drink_stop")));
			DrinkLineLang = LyudText::Language();
			bDrinkLine = true;
		}
	}
}

void ULyudInventoryUI::Lock(bool bLock)
{
	const bool bWasLocked = LockCount > 0;
	LockCount = bLock ? LockCount + 1 : FMath::Max(0, LockCount - 1);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || bWasLocked == (LockCount > 0))
	{
		return;
	}
	PC->SetIgnoreLookInput(bLock);
	PC->SetIgnoreMoveInput(bLock);
	PC->bShowMouseCursor = bLock;
	if (bLock)
	{
		PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
	}
}

void ULyudInventoryUI::Open()
{
	if (bShop)
	{
		return;
	}
	if (ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this))
	{
		GameScreen->Open(ELyudScreenTab::Inventory);
	}
}

void ULyudInventoryUI::OpenShop(const FText& Title, const TArray<FLyudShopGood>& Goods)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	ULyudInventory* Inv = ULyudInventory::Get(World);
	if (!Viewport || !Inv || !CanOpen())
	{
		return;
	}
	ShopGoods = Goods;
	Shop = SNew(SLyudShop).Owner(this).Inventory(Inv).Title(Title).Goods(Goods);
	Viewport->AddViewportWidgetContent(Shop.ToSharedRef(), 70);
	Inv->OnChanged.AddWeakLambda(this, [this] { if (Shop) { Shop->MarkDirty(); } });
	bShop = true;
	ShopOpenedFrame = GFrameCounter;
	Lock(true);
}

bool ULyudInventoryUI::BuyShopGood(int32 Index)
{
	ULyudInventory* Inv = ULyudInventory::Get(GetWorld());
	// a good of no units (a data slip) takes no money: Add would give nothing for it
	if (!Inv || !bShop || !ShopGoods.IsValidIndex(Index) || ShopGoods[Index].Count < 1 || !Inv->Spend(ShopGoods[Index].Price))
	{
		return false;
	}
	Inv->Add(ShopGoods[Index].Item, ShopGoods[Index].Count);
	LastBoughtPrice = ShopGoods[Index].Price;
	OnShopBought.Broadcast(ShopGoods[Index].Item, ShopGoods[Index].Count);
	return true;
}

void ULyudInventoryUI::ShopSelect(int32 Delta)
{
	if (Shop)
	{
		Shop->Select(Delta);
	}
}

void ULyudInventoryUI::ShopScroll(float Notches)
{
	if (Shop)
	{
		Shop->ScrollBy(Notches);
	}
}

bool ULyudInventoryUI::ShopState(int32& OutSelected, float& OutOffset, float& OutEnd) const
{
	if (!Shop)
	{
		return false;
	}
	OutSelected = Shop->GetSelected();
	OutOffset = Shop->GetScrollOffset();
	OutEnd = Shop->GetScrollEnd();
	return true;
}

void ULyudInventoryUI::CloseShop(bool bAtOnce)
{
	if (!bShop)
	{
		return;
	}
	bShop = false;
	if (UWorld* World = GetWorld())
	{
		if (UGameViewportClient* Viewport = World->GetGameViewport(); Viewport && Shop)
		{
			if (bAtOnce)
			{
				Viewport->RemoveViewportWidgetContent(Shop.ToSharedRef());
			}
			else
			{
				// fades out on its own and leaves the viewport then; from here on it is no longer this screen's (Shop is reset
				// below: a T at once opens a new one over it, the keys and the mouse go to the game this frame)
				const TSharedRef<SWidget> Going = Shop.ToSharedRef();
				SLyudFade::FadeAway(Going, [WeakViewport = TWeakObjectPtr<UGameViewportClient>(Viewport), WeakGoing = TWeakPtr<SWidget>(Going)]
				{
					UGameViewportClient* V = WeakViewport.Get();
					if (const TSharedPtr<SWidget> G = WeakGoing.Pin(); V && G.IsValid())
					{
						V->RemoveViewportWidgetContent(G.ToSharedRef());
					}
				});
			}
		}
		if (ULyudInventory* Inv = ULyudInventory::Get(World))
		{
			Inv->OnChanged.RemoveAll(this);
		}
	}
	Shop.Reset();
	ShopClosedFrame = GFrameCounter;
	Lock(false);
}

void ULyudInventoryUI::Close()
{
	if (ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this))
	{
		GameScreen->Close();
	}
}

void ULyudInventoryUI::SetPrompt(const UObject* Key, const FText& Text)
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	if (Text.IsEmpty())
	{
		// The owner, or an owner that was destroyed without clearing its line (stale key).
		if ((PromptKey.Get() == Key || PromptKey.IsStale()) && Prompt)
		{
			// it fades out and collapses; the widget stays in the viewport for the next one
			Prompt->Hide();
			PromptKey.Reset();
		}
		return;
	}
	if (!Prompt)
	{
		Prompt = SNew(SLyudPrompt);
		Viewport->AddViewportWidgetContent(Prompt.ToSharedRef(), 60);
		// (its desired height counts its 120 from the screen's foot; collapsed when no line is offered)
		LyudHudLayout::AddBottomPiece(Prompt.ToSharedRef(), 0.f);
	}
	PromptKey = Key;
	Prompt->SetText(Text);
}

UTexture2D* ULyudInventoryUI::IconTexture(FName Id)
{
	IconBrush(Id);
	const TObjectPtr<UTexture2D>* T = Icons.Find(Id);
	return T ? T->Get() : nullptr;
}

const FSlateBrush* ULyudInventoryUI::IconBrush(FName Id)
{
	// the icons carry words (/Inventory/Localized/<lang>/): the language was switched in the settings, so every brush handed
	// out so far is refilled in place (widgets keep pointers to them) with the new language's picture
	auto FillBrush = [this](FName ItemId, FSlateBrush& Target)
	{
		if (UTexture2D* Tex = LyudText::LoadTexture(TEXT("Inventory"), FString(TEXT("T_Icon_")) + ItemId.ToString()))
		{
			Icons.Add(ItemId, Tex);
			Target.SetResourceObject(Tex);
			Target.TintColor = FSlateColor(FLinearColor::White);
			Target.DrawAs = ESlateBrushDrawType::Image;
		}
		else
		{
			Icons.Remove(ItemId);
			Target.SetResourceObject(nullptr);
			Target.TintColor = FLinearColor(0.3f, 0.3f, 0.35f, 1.f);
			Target.DrawAs = ESlateBrushDrawType::Box;
		}
	};
	if (IconLanguage != LyudText::Language())
	{
		IconLanguage = LyudText::Language();
		for (const TPair<FName, TSharedPtr<FSlateBrush>>& Pair : Brushes)
		{
			if (Pair.Value)
			{
				FillBrush(Pair.Key, *Pair.Value);
			}
		}
	}
	if (const TSharedPtr<FSlateBrush>* B = Brushes.Find(Id))
	{
		return B->Get();
	}
	TSharedPtr<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->ImageSize = FVector2D(80.f, 80.f);
	FillBrush(Id, *Brush);
	Brushes.Add(Id, Brush);
	return Brush.Get();
}

AActor* ULyudInventoryUI::SpawnHeld(FName Id, const FVector& Pos)
{
	UWorld* World = GetWorld();
	const FLyudItemDef* Def = ULyudInventory::FindDef(Id);
	if (!World || !Def)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!Def->Flavor.IsNone())
	{
		ABottleItem* Bottle = World->SpawnActor<ABottleItem>(Pos, FRotator::ZeroRotator, Params);
		if (Bottle)
		{
			Bottle->Init(Def->Flavor, Def->Id == TEXT("empty_bottle") ? 0.f : 1.f);
		}
		return Bottle;
	}
	if (Def->Look != ELyudItemLook::Auto)
	{
		ALyudGoodsItem* Goods = World->SpawnActor<ALyudGoodsItem>(Pos, FRotator::ZeroRotator, Params);
		if (Goods)
		{
			Goods->Init(Def->Id);
		}
		return Goods;
	}
	// a find of the crows' (a key, a coin, a ring, an acorn...) handed across: its own little mesh, the one the birds carry
	// (ACorvidItemsRenderer's /Game/Birds/Items/SM_CorvidItem_<Kind>, at its own size; it was a grey ball)
	UStaticMesh* FindMesh = nullptr;
	{
		static const TCHAR* const FindKinds[][2] = {
			{ TEXT("find_acorn"), TEXT("Acorn") }, { TEXT("find_hazelnut"), TEXT("Hazelnut") }, { TEXT("find_walnut"), TEXT("Walnut") },
			{ TEXT("find_pinecone"), TEXT("PineCone") }, { TEXT("find_mussel"), TEXT("Mussel") }, { TEXT("find_bottlecap"), TEXT("BottleCap") },
			{ TEXT("find_foil"), TEXT("Foil") }, { TEXT("find_ring"), TEXT("Ring") }, { TEXT("find_button"), TEXT("Button") },
			{ TEXT("find_coin"), TEXT("Coin") }, { TEXT("find_key"), TEXT("Key") }, { TEXT("find_seaglass"), TEXT("SeaGlass") } };
		for (const auto& FindKind : FindKinds)
		{
			if (Def->Id == FindKind[0])
			{
				const FString MeshName = FString(TEXT("SM_CorvidItem_")) + FindKind[1];
				FindMesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Birds/Items/%s.%s"), *MeshName, *MeshName), nullptr, LOAD_NoWarn | LOAD_Quiet);
				break;
			}
		}
	}
	// a plain round item (the apple): an engine sphere
	AStaticMeshActor* Ball = World->SpawnActor<AStaticMeshActor>(Pos, FRotator::ZeroRotator, Params);
	if (Ball)
	{
		Ball->SetMobility(EComponentMobility::Movable);
		UStaticMeshComponent* C = Ball->GetStaticMeshComponent();
		C->SetStaticMesh(FindMesh ? FindMesh : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		C->SetWorldScale3D(FindMesh ? FVector::OneVector : FVector(Def->Radius * 2.f / 100.f));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// carried in the hand, it moves every frame: out of Lumen and distance-field lighting
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->MarkRenderStateDirty();
		// (a find's mesh keeps its own material)
		UMaterialInterface* Base = FindMesh ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (Base)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Ball);
			// the apple's red only on the apple: a fish, a find, a cut key or a coat handed across (no look of their own) was an
			// apple in the hand; they keep their own tint (the table's grey)
			MID->SetVectorParameterValue(TEXT("Color"), Def->Id == TEXT("apple") ? FLinearColor(0.55f, 0.12f, 0.04f) : Def->Tint);
			C->SetMaterial(0, MID);
		}
	}
	return Ball;
}

void ULyudInventoryUI::Place(FName Id)
{
	if (ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this); GameScreen && GameScreen->IsOpen())
	{
		TWeakObjectPtr<ULyudInventoryUI> Self = this;
		GameScreen->CloseThen([Self, Id] { if (Self.IsValid()) { Self->Place(Id); } });
		return;
	}
	if (Id == UBirdFeederSubsystem::FeederItem)
	{
		if (UBirdFeederSubsystem* Feeders = UBirdFeederSubsystem::Get(this))
		{
			Feeders->PlaceFromPocket();
		}
	}
}

void ULyudInventoryUI::Use(FName Id)
{
	UWorld* World = GetWorld();
	ULyudInventory* Inv = ULyudInventory::Get(World);
	const FLyudItemDef* Def = ULyudInventory::FindDef(Id);
	AHeroCharacter* Hero = Cast<AHeroCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	UHeroReachComponent* Reach = UHeroReachComponent::Get(Hero);
	if (!Inv || !Def || !Reach || Reach->IsBusy() || Inv->Count(Id) < 1 || Def->Kind == ELyudItemKind::Misc || Def->Kind == ELyudItemKind::Feed || Def->Kind == ELyudItemKind::Place)
	{
		return;
	}
	if (Def->Kind == ELyudItemKind::Wear)
	{
		// a coat or a lamp is put on, not eaten (Inventory.Use with a worn thing brought it to the mouth three times and
		// took it from the pocket as "eaten")
		Inv->Wear(Id);
		return;
	}
	if (Def->Kind == ELyudItemKind::Food)
	{
		// food comes into the hand and is eaten there with the mouse (ULyudFoodSubsystem, ULyudHandUse)
		Inv->Equip(Id);
		if (ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this); GameScreen && GameScreen->IsOpen())
		{
			GameScreen->Close();
		}
		return;
	}
	if (ULyudGameScreen* GameScreen = ULyudGameScreen::Get(this); GameScreen && GameScreen->IsOpen())
	{
		// the diary goes back in the bag first: the hand that holds it takes the drink
		TWeakObjectPtr<ULyudInventoryUI> Self = this;
		GameScreen->CloseThen([Self, Id] { if (Self.IsValid()) { Self->Use(Id); } });
		return;
	}

	// the item comes out of the pocket: it is made at the right hip, just ahead of the overshirt's side, below the view (the
	// way the reach's Stow takes it back in, PocketWay), and the hand takes it there and brings it up. Made where the hand
	// holds it up (38 cm in front of the eyes) it popped into being in mid-air and the hand went out to it.
	const APlayerController* PC = Cast<APlayerController>(Hero->GetController());
	const FRotator Yaw(0.f, PC ? PC->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw, 0.f);
	const FVector Pos = Hero->EyeLocation() + Yaw.RotateVector(FVector(16.f, 34.f, -46.f));
	AActor* Held = SpawnHeld(Id, Pos);
	if (!Held)
	{
		return;
	}
	// hidden in the pocket until the fingers close on it (UHeroReachComponent::AttachHeld shows it, attached and lit as the
	// hand is): never a frame of it standing on its own in the air
	Held->SetActorHiddenInGame(true);
	FReachItem Item;
	if (ABottleItem* Bottle = Cast<ABottleItem>(Held))
	{
		Bottle->SetActorRotation(Yaw);
		Item = Bottle->MakeReachItem();
	}
	else if (ALyudGoodsItem* Goods = Cast<ALyudGoodsItem>(Held))
	{
		Goods->SetActorRotation(Yaw);
		Item = Goods->MakeReachItem();
	}
	else
	{
		Item.Actor = Held;
		Item.Center = Pos;
		Item.Axis = FVector::UpVector;
		Item.Radius = Def->Radius;
		Item.Front = Yaw.Vector();
	}
	const FName Leaves = Def->Leaves;
	TWeakObjectPtr<AActor> WeakHeld = Held;
	TWeakObjectPtr<UHeroReachComponent> WeakReach = Reach;
	TWeakObjectPtr<ULyudInventoryUI> Self = this;
	auto Consumed = [Self, Id, Leaves, WeakReach]()
	{
		if (UHeroReachComponent* R = WeakReach.Get())
		{
			// put down after a sip or none (Tab, Esc): the bottle goes back into the pocket with what is left in it (the open
			// bottle's share in Started, as an open pack's or a bitten food's; saved with the pocket), nothing drunk counted
			if (R->WasCut() && Self.IsValid() && Self->DrinkLeft > 0.15f)
			{
				const float Kept = Self->DrinkLeft;
				if (ULyudInventory* I = ULyudInventory::Get(Self.Get()); I && I->Count(Id) > 0)
				{
					if (Kept < 0.999f)
					{
						I->Started.Add(Id, Kept);
					}
					else
					{
						I->Started.Remove(Id);
					}
				}
				R->Stow(nullptr);
				return;
			}
			R->Stow([Self, Id, Leaves]()
			{
				// gone from the pocket meanwhile (given away, sold): no "eat" and no empty bottle out of nothing
				ULyudInventory* I = Self.IsValid() ? ULyudInventory::Get(Self.Get()) : nullptr;
				if (I && I->Count(Id) > 0)
				{
					I->Started.Remove(Id);     // the open one is finished: the next of them is full
				}
				if (I && I->Remove(Id))
				{
					// drunk or eaten to the end ("use" is sent for anything that leaves the pocket, a thing handed over too)
					ULyudQuests::Notify(I, TEXT("eat"), Id.ToString());
					if (!Leaves.IsNone())
					{
						I->Add(Leaves);
					}
				}
			});
		}
	};
	bool bStarted = false;
	if (Def->Kind == ELyudItemKind::Drink)
	{
		// an open bottle put back earlier comes out as it went in (it came back full): its level, a shorter drink, and the
		// swallows already had not heard again
		const float* OpenShare = Inv->Started.Find(Id);
		const float Start = OpenShare ? FMath::Clamp(*OpenShare, 0.05f, 1.f) : 1.f;
		DrinkLeft = Start;
		Gulps = SwallowsDue(Start);
		DrinkId = Id;
		if (ABottleItem* Opened = Cast<ABottleItem>(Held))
		{
			Opened->SetLevel(Start);
		}
		bStarted = Reach->Drink(Item, 4.5f * FMath::Max(Start, 0.3f),
			[WeakHeld, Self, Start](float Left)
			{
				const float Level = Start * Left;
				if (ABottleItem* B = Cast<ABottleItem>(WeakHeld.Get()))
				{
					B->SetLevel(Level);
				}
				else if (ALyudGoodsItem* G = Cast<ALyudGoodsItem>(WeakHeld.Get()))
				{
					G->SetLevel(Left);      // an open glass (tea, kvass, mors): its level goes down as he drinks
				}
				if (ULyudInventoryUI* UI = Self.Get())
				{
					UI->OnSip(Level);
				}
			},
			Consumed);
		bDrinking = bStarted;
		if (bStarted && Cast<ABottleItem>(Held))
		{
			// the bottle out of the pocket: its glass knocks once against the hand
			if (ULyudSoundscapeSubsystem* Sound = ULyudSoundscapeSubsystem::Get(this))
			{
				Sound->PlayEffect(TEXT("rest_glass"), Pos, 0.2f);
			}
		}
	}
	else
	{
		const FVector Scale0 = Held->GetActorScale3D();
		bStarted = Reach->Eat(Item, 3, [WeakHeld, Scale0](float Left) { if (AActor* A = WeakHeld.Get()) { A->SetActorScale3D(Scale0 * FMath::Lerp(0.55f, 1.f, Left)); } }, Consumed);
	}
	bUsing = bStarted;
	if (!bStarted)
	{
		// the hand never took it: no bottle left hanging in the air in front of the hero
		Held->Destroy();
	}
}

// --- dev commands for headless checks: the screen and the hand without the keyboard ---
static FAutoConsoleCommandWithWorldAndArgs GInvOpen(TEXT("Inventory.Open"), TEXT("Inventory.Open [0]: opens (or with 0 closes) the inventory screen"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
		{
			if (Args.Num() > 0 && FCString::Atoi(*Args[0]) == 0)
			{
				UI->Close();
			}
			else
			{
				UI->Open();
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GInvEarn(TEXT("Inventory.Earn"), TEXT("Inventory.Earn <roubles>: puts roubles in the pocket (headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventory* Inv = ULyudInventory::Get(World))
		{
			Inv->Earn(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 100);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GInvGive(TEXT("Inventory.Give"), TEXT("Inventory.Give <item id> [n]: puts n (1) of an item in the pocket (headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventory* Inv = ULyudInventory::Get(World); Inv && Args.Num() > 0 && ULyudInventory::FindDef(FName(*Args[0])))
		{
			Inv->Add(FName(*Args[0]), Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GInvPrompt(TEXT("Inventory.Prompt"), TEXT("Inventory.Prompt [text]: shows the interaction prompt (without text hides it; headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventoryUI* UI = ULyudInventoryUI::Get(World))
		{
			UI->SetPrompt(UI, FText::FromString(FString::Join(Args, TEXT(" "))));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GInvEquip(TEXT("Inventory.Equip"), TEXT("Inventory.Equip <item id> | none: puts the item in the hero's hand"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventory* Inv = ULyudInventory::Get(World))
		{
			Inv->Equip(Args.Num() > 0 && Args[0] != TEXT("none") ? FName(*Args[0]) : FName());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GInvUse(TEXT("Inventory.Use"), TEXT("Inventory.Use <item id>: uses one from the pocket as the inventory screen's Use does (drinks a bottle, eats, reads; headless checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ULyudInventoryUI* UI = Args.Num() > 0 ? ULyudInventoryUI::Get(World) : nullptr)
		{
			UI->Use(FName(*Args[0]));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GShopScroll(TEXT("Shop.Scroll"),
	TEXT("Shop.Scroll wheel <notches> | select <rows> | end: scrolls or moves the selection of the open trade list and logs SHOPSCROLL (checks)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		if (!UI)
		{
			return;
		}
		const FString What = Args.Num() > 0 ? Args[0] : TEXT("");
		const float N = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f;
		if (What == TEXT("wheel"))
		{
			UI->ShopScroll(N);
		}
		else if (What == TEXT("select"))
		{
			UI->ShopSelect(FMath::RoundToInt(N));
		}
		else if (What == TEXT("end"))
		{
			UI->ShopSelect(1000);
		}
		int32 Sel = -1;
		float Offset = 0.f, End = 0.f;
		const bool bOpen = UI->ShopState(Sel, Offset, End);
		UE_LOG(LogTemp, Warning, TEXT("SHOPSCROLL open %d selected %d offset %.0f end %.0f"), bOpen ? 1 : 0, Sel, Offset, End);
	}));

static FAutoConsoleCommandWithWorldAndArgs GShopOpen(TEXT("Shop.Open"), TEXT("Shop.Open [buy index | close]: opens the club owner's trade screen (headless checks); with an index, buys that good; close closes it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ULyudInventoryUI* UI = ULyudInventoryUI::Get(World);
		if (!UI)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0] == TEXT("close"))
		{
			UI->CloseShopForTest();
			return;
		}
		if (Args.Num() > 0 && UI->IsShopOpen())
		{
			UE_LOG(LogTemp, Warning, TEXT("SHOPTEST buy %d -> %d, rubles %d, feed %d"), FCString::Atoi(*Args[0]), UI->BuyShopGood(FCString::Atoi(*Args[0])) ? 1 : 0,
				ULyudInventory::Get(World)->Rubles, ULyudInventory::Get(World)->Count(TEXT("bird_feed")));
			return;
		}
		// the club owner's goods, as he sells them at his window
		TActorIterator<ABoothOwner> Owner(World);
		TArray<FLyudShopGood> Goods = { FLyudShopGood{ TEXT("bird_feed"), 12, 5 } };
		if (Owner)
		{
			Goods = (*Owner)->Goods();
		}
		UI->OpenShop(LyudText::Get(TEXT("ui.shop.title"), { FStringFormatArg(LyudText::Get(TEXT("npc.owner.name")).ToString()) }), Goods);
		UE_LOG(LogTemp, Warning, TEXT("SHOPTEST open -> %d"), UI->IsShopOpen() ? 1 : 0);
	}));
