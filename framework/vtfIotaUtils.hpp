#pragma once

#include "vtfVector.hpp"

namespace vtf
{

template<class V, size_t N> void iotav(std::vector<VecX<V,N>>& vv, uint32_t seed, uint32_t step = 1)
{
    for (add_ref<VecX<V,N>> v : vv)
        for (add_ref<V> u : v)
        {
            u = seed;
            seed += step;
        }
}

template<class V, size_t N> void iotav(std::vector<VecX<V, N>>& vv, VecX<V, N> seed,
           uint32_t step = 1, uint32_t incrementElement = 0)
{
    for (add_ref<VecX<V,N>> u : vv)
    {
        u = seed;
        seed[incrementElement] += step;
    }
}

template<class Y> void iotav(std::vector<Y>& v, uint32_t seed, uint32_t step = 1)
{
    for (add_ref<Y> y : v)
    {
        y = seed;
        seed += step;
    }
}

} // namespace vtf
