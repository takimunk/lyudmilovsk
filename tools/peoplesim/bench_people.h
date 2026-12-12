// tools/peoplesim/run.sh bench [weekday hour seconds hz]: the cost of FWorld::Step as the game calls it
// (UPeopleLifeSubsystem::Tick: at the calendar's usual time scale of 1, one Step of the frame's time a frame). The town is
// loaded as the game loads it (homes, the railway, the manners, Opt.SettleBatch 24), placed half an hour before the
// asked hour (Wednesday noon unless told) and run up to it in steps of a second; then the asked seconds (60) are
// stepped at the asked rate (60 Hz) and timed. Prints ms per step and a checksum of the final state: an optimisation
// that changes anything changes the checksum. The life has no camera: everybody is stepped every frame.
// Included by peoplesim.cpp.

static int BenchTown(int Argc, char** Argv)
{
	const int Weekday = Argc > 2 ? std::atoi(Argv[2]) : 2;
	const float Hour = Argc > 3 ? (float)std::atof(Argv[3]) : 12.f;
	const float Seconds = Argc > 4 ? (float)std::atof(Argv[4]) : 60.f;
	const float Hz = Argc > 5 ? (float)std::atof(Argv[5]) : 60.f;
	FWorld W;
	W.Opt.SettleBatch = 24;
	if (!W.Load(DataDir, AnimalsDir))
	{
		std::printf("load failed: %s\n", W.LastError.c_str());
		return 1;
	}
	W.AssignHomes();
	AttachRail(W);
	LyudPeople::FManners Manners;
	if (Manners.Load(ReadFile(std::string(DataDir) + "/manners.json")))
	{
		Manners.Bind(W);
		Manners.ApplyLikes(W);
	}
	FClock C = FClock::At(Weekday, Hour - 0.5f);
	C.Set(W);
	W.TempC = 14.f;
	W.Resettle();
	auto StepBy = [&](float Dt)
	{
		// the game's order: the clock's fields from the calendar, the life's own time carried on by Step
		const double Was = W.Time;
		C.Seconds += Dt;
		C.Set(W);
		W.Time = Was;
		const auto T0 = std::chrono::steady_clock::now();
		W.Step(Dt);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		W.Events.clear();
		return Ms;
	};
	for (int I = 0; I < 1800; I++)
	{
		StepBy(1.f);
	}
	int Town = 0, ByState[8] = {}, Outdoors = 0;
	for (const FPerson& P : W.People)
	{
		Town += P.bTown ? 1 : 0;
		ByState[(int)P.State & 7]++;
		Outdoors += P.bIndoors ? 0 : 1;
	}
	std::printf("peoplesim bench: %zu people (%d townsfolk), %zu activities, %zu places, %zu slots; weekday %d hour %.2f: %d idle, %d going, %d outdoors; %.0f s at %.0f Hz\n",
		W.People.size(), Town, W.Activities.size(), W.Places.size(), W.Slots.size(), W.Weekday, W.Hour, ByState[(int)EState::Idle], ByState[(int)EState::Going], Outdoors, Seconds, Hz);
	const int Steps = (int)(Seconds * Hz);
	std::vector<double> Ms;
	Ms.reserve((size_t)Steps);
	for (int I = 0; I < Steps; I++)
	{
		Ms.push_back(StepBy(1.f / Hz));
	}
	// FNV-1a over everybody's state
	uint64_t Sum = 1469598103934665603ull;
	auto Mix = [&Sum](const void* P, size_t N)
	{
		const unsigned char* B = (const unsigned char*)P;
		for (size_t K = 0; K < N; K++)
		{
			Sum = (Sum ^ B[K]) * 1099511628211ull;
		}
	};
	for (const FPerson& P : W.People)
	{
		const float F[] = { P.Pos.X, P.Pos.Y, P.Pos.Z, P.Yaw, P.Speed, P.Minutes, P.Transit, P.Think, P.Recheck };
		const int N[] = { (int)P.State, P.Activity, P.Place, P.Slot, (int)P.Pose, P.Partner, P.PathI, (int)P.Path.size(), (int)P.Rng, P.Reserved, P.Bike, (int)P.bIndoors };
		const double D[] = { P.Until, P.StateStart, P.WanderAt };
		Mix(F, sizeof F);
		Mix(N, sizeof N);
		Mix(D, sizeof D);
		Mix(P.N, sizeof P.N);
	}
	std::vector<double> Sorted = Ms;
	std::sort(Sorted.begin(), Sorted.end());
	double Total = 0.0;
	for (double M : Ms)
	{
		Total += M;
	}
	const size_t Count = Ms.size();
	std::printf("peoplesim bench: %zu steps: mean %.4f ms, p50 %.4f, p95 %.4f, p99 %.4f, max %.4f ms per step\n", Count, Total / (double)Count,
		Sorted[Count / 2], Sorted[Count * 95 / 100], Sorted[Count * 99 / 100], Sorted.back());
	std::printf("peoplesim bench: checksum %016llx\n", (unsigned long long)Sum);
	return 0;
}
