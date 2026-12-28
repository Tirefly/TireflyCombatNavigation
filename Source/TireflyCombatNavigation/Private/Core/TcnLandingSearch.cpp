// Copyright Tirefly. All Rights Reserved.

#include "Core/TcnLandingSearch.h"



FTcnLandingSearch::FTcnLandingSearch(
	FVector2D Bounds,
	double InRadius)
	: Limit(Bounds - FVector2D(InRadius, InRadius))
	, Radius(InRadius)
{
}

void FTcnLandingSearch::Block(
	FVector2D Low,
	FVector2D High,
	double AddedRadius,
	ETcnLandingReason Reason)
{
	Blocks.Add(FBlock{ Low, High, Radius + AddedRadius, Reason });
}

ETcnLandingReason FTcnLandingSearch::Check(FVector2D Center) const
{
	if (Center.ContainsNaN() || Limit.X < Radius || Limit.Y < Radius ||
		Center.X < Radius - UE_DOUBLE_SMALL_NUMBER || Center.Y < Radius - UE_DOUBLE_SMALL_NUMBER ||
		Center.X > Limit.X + UE_DOUBLE_SMALL_NUMBER || Center.Y > Limit.Y + UE_DOUBLE_SMALL_NUMBER)
	{
		return ETcnLandingReason::LR_OutsideBounds;
	}
	for (const FBlock& Obstacle : Blocks)
	{
		const FVector2D Closest(
			FMath::Clamp(Center.X, Obstacle.Low.X, Obstacle.High.X),
			FMath::Clamp(Center.Y, Obstacle.Low.Y, Obstacle.High.Y));
		// 圆周相切允许落位；仅抵消旋转和边界求交的浮点误差。
		const double Tolerance = FMath::Min(UE_DOUBLE_SMALL_NUMBER, Obstacle.Padding * 1.e-9);
		if ((Center - Closest).SizeSquared() < FMath::Square(Obstacle.Padding - Tolerance))
		{
			return Obstacle.Reason;
		}
	}
	return ETcnLandingReason::LR_Success;
}

bool FTcnLandingSearch::Find(
	const FTcnLandingQuery& Query,
	FVector2D& OutCenter) const
{
	const FVector2D Desired(Query.DesiredLocation);
	const bool bOnLine = Query.Mode == ETcnLandingMode::LM_Shorten;
	const FVector2D Origin = bOnLine ? FVector2D(Query.DirectionOrigin) : Desired;
	const FVector2D Delta = Origin - Desired;
	if (Limit.X < Radius || Limit.Y < Radius || (bOnLine && Delta.IsZero()))
	{
		return false;
	}

	bool bFound = false;
	double BestDistance = bOnLine ? Delta.Size() : Query.SearchRadius;
	auto Consider = [&](FVector2D Candidate)
	{
		const double Distance = (Candidate - Desired).Size();
		if (Distance > BestDistance + UE_DOUBLE_SMALL_NUMBER ||
			(bFound && Distance >= BestDistance - UE_DOUBLE_SMALL_NUMBER) ||
			Check(Candidate) != ETcnLandingReason::LR_Success)
		{
			return;
		}
		OutCenter = Candidate;
		BestDistance = Distance;
		bFound = true;
	};

	// 指定点已在调用方检查。最近的可行点必在某个边界投影或两条边界的交点上。
	// 沿线模式只求原线段与边界相交，避免离散步长漏掉很窄的合法区间。
	TArray<FEdge> Edges;
	TArray<FCircle> Circles;
	auto AddOutline = [&](FVector2D Low, FVector2D High, double Padding)
	{
		Edges.Add(FEdge{ { Low.X, Low.Y - Padding }, { High.X, Low.Y - Padding } });
		Edges.Add(FEdge{ { Low.X, High.Y + Padding }, { High.X, High.Y + Padding } });
		Edges.Add(FEdge{ { Low.X - Padding, Low.Y }, { Low.X - Padding, High.Y } });
		Edges.Add(FEdge{ { High.X + Padding, Low.Y }, { High.X + Padding, High.Y } });
	};
	AddOutline(FVector2D(Radius, Radius), Limit, 0.0);
	for (const FBlock& Obstacle : Blocks)
	{
		Circles.Add(FCircle{ Obstacle.Low, Obstacle.Padding });
		if (Obstacle.Low != Obstacle.High)
		{
			AddOutline(Obstacle.Low, Obstacle.High, Obstacle.Padding);
			Circles.Add(FCircle{ Obstacle.High, Obstacle.Padding });
			Circles.Add(FCircle{ { Obstacle.Low.X, Obstacle.High.Y }, Obstacle.Padding });
			Circles.Add(FCircle{ { Obstacle.High.X, Obstacle.Low.Y }, Obstacle.Padding });
		}
	}

	auto IntersectEdges = [&](const FEdge& A, const FEdge& B)
	{
		const FVector2D U = A.End - A.Start;
		const FVector2D V = B.End - B.Start;
		const double Cross = FVector2D::CrossProduct(U, V);
		if (Cross == 0.0)
		{
			return;
		}
		const FVector2D Relative = B.Start - A.Start;
		const double T = FVector2D::CrossProduct(Relative, V) / Cross;
		const double S = FVector2D::CrossProduct(Relative, U) / Cross;
		if (T >= 0.0 && T <= 1.0 && S >= 0.0 && S <= 1.0)
		{
			Consider(A.Start + T * U);
		}
	};
	auto IntersectCircle = [&](const FEdge& Edge, const FCircle& Circle)
	{
		const FVector2D Segment = Edge.End - Edge.Start;
		const double Length = Segment.Size();
		if (Length == 0.0)
		{
			return;
		}
		const FVector2D Axis = Segment / Length;
		const FVector2D Offset = Circle.Center - Edge.Start;
		const double Along = FVector2D::DotProduct(Offset, Axis);
		const double SpanSquared = FMath::Square(Circle.Radius) - FMath::Square(FVector2D::CrossProduct(Offset, Axis));
		if (SpanSquared < -UE_DOUBLE_SMALL_NUMBER)
		{
			return;
		}
		const double Span = FMath::Sqrt(FMath::Max(0.0, SpanSquared));
		for (double D : { Along - Span, Along + Span })
		{
			if (D >= 0.0 && D <= Length)
			{
				Consider(Edge.Start + Axis * D);
			}
		}
	};

	if (bOnLine)
	{
		Consider(Origin);
		const FEdge Route{ Desired, Origin };
		for (const FEdge& Edge : Edges)
		{
			IntersectEdges(Route, Edge);
		}
		for (const FCircle& Circle : Circles)
		{
			IntersectCircle(Route, Circle);
		}
		return bFound;
	}

	for (int32 Index = 0; Index < Edges.Num(); ++Index)
	{
		const FEdge& Edge = Edges[Index];
		const FVector2D Closest(
			FMath::Clamp(Desired.X, Edge.Start.X, Edge.End.X),
			FMath::Clamp(Desired.Y, Edge.Start.Y, Edge.End.Y));
		if ((Closest - Desired).Size() > BestDistance + UE_DOUBLE_SMALL_NUMBER)
		{
			continue;
		}
		Consider(Closest);
		for (int32 Other = Index + 1; Other < Edges.Num(); ++Other)
		{
			IntersectEdges(Edge, Edges[Other]);
		}
		for (const FCircle& Circle : Circles)
		{
			IntersectCircle(Edge, Circle);
		}
	}
	for (int32 Index = 0; Index < Circles.Num(); ++Index)
	{
		const FCircle& A = Circles[Index];
		const FVector2D Offset = Desired - A.Center;
		const double Length = Offset.Size();
		if (FMath::Abs(Length - A.Radius) > BestDistance + UE_DOUBLE_SMALL_NUMBER)
		{
			continue;
		}
		const FVector2D Direction = Length > 0.0 ? Offset / Length : FVector2D(1.0, 0.0);
		Consider(A.Center + Direction * A.Radius);
		for (int32 Other = Index + 1; Other < Circles.Num(); ++Other)
		{
			const FCircle& B = Circles[Other];
			const FVector2D AB = B.Center - A.Center;
			const double D = AB.Size();
			if (D == 0.0 || D > A.Radius + B.Radius || D < FMath::Abs(A.Radius - B.Radius))
			{
				continue;
			}
			const double Along = (D * D + A.Radius * A.Radius - B.Radius * B.Radius) / (2.0 * D);
			const double Half = FMath::Sqrt(FMath::Max(0.0, A.Radius * A.Radius - Along * Along));
			const FVector2D Axis = AB / D;
			const FVector2D Normal(-Axis.Y, Axis.X);
			const FVector2D Base = A.Center + Axis * Along;
			Consider(Base + Normal * Half);
			Consider(Base - Normal * Half);
		}
	}
	return bFound;
}
