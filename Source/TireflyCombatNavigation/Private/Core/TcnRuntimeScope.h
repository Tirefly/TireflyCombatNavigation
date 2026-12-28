// Copyright Tirefly. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include <atomic>



// 同一进程的所有导航世界共享发号器。仅在创建世界或重置时调用，不参加随机种子、排序或寻路。
namespace TcnRuntimeScope
{
	// 返回本进程新分配的正数作用域，避免 UE 世界切换后重用旧身份。
	inline int64 Allocate()
	{
		static std::atomic<int64> NextId{ 1 };
		const int64 Id = NextId.fetch_add(1, std::memory_order_relaxed);
		check(Id > 0);
		return Id;
	}
}
