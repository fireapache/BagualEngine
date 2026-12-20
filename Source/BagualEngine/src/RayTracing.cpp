// clang-format off
#include "Bagual.pch.h"
// clang-format on

#include "RayTracing.h"

#define TINYBVH_IMPLEMENTATION
#include <tiny_bvh.h>

namespace bgl
{
	struct BRayTraceScene::Impl
	{
		// kept alive for the BVH's lifetime
		std::vector< tinybvh::bvhvec4 > vertices;
		tinybvh::BVH4_CPU bvh;
		bool bBuilt{ false };
	};

	BRayTraceScene::BRayTraceScene()
		: m_impl( std::make_unique< Impl >() )
	{
	}

	BRayTraceScene::~BRayTraceScene() = default;

	void BRayTraceScene::addTriangles( const BArray< float >& triangleSoup )
	{
		const size_t vertexCount = triangleSoup.size() / 4;
		auto& vertices = m_impl->vertices;
		vertices.reserve( vertices.size() + vertexCount );
		for( size_t i = 0; i < vertexCount; ++i )
		{
			const float* v = triangleSoup.data() + 4 * i;
			vertices.emplace_back( v[ 0 ], v[ 1 ], v[ 2 ], 0.f );
		}
	}

	void BRayTraceScene::build()
	{
		const auto triangleCount = static_cast< uint32_t >( m_impl->vertices.size() / 3 );
		m_impl->bBuilt = triangleCount > 0;
		if( m_impl->bBuilt )
		{
			m_impl->bvh.Build( m_impl->vertices.data(), triangleCount );
		}
	}

	bool BRayTraceScene::intersect( const BVec3f& orig, const BVec3f& dir, BRayHit& hit ) const
	{
		if( !m_impl->bBuilt )
		{
			return false;
		}

		tinybvh::Ray ray( tinybvh::bvhvec3( orig.x, orig.y, orig.z ), tinybvh::bvhvec3( dir.x, dir.y, dir.z ) );
		m_impl->bvh.Intersect( ray );

		if( ray.hit.t >= BVH_FAR )
		{
			return false;
		}

		hit.t = ray.hit.t;
		hit.u = ray.hit.u;
		hit.v = ray.hit.v;
		hit.prim = ray.hit.prim;
		return true;
	}
} // namespace bgl
