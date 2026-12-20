#pragma once

#include "Types.h"
#include <cstdint>
#include <memory>

namespace bgl
{
	struct BRayHit
	{
		// distance along the ray and barycentric coordinates of the hit
		float t{ 0.f };
		float u{ 0.f };
		float v{ 0.f };
		// index of the hit triangle in the scene
		uint32_t prim{ 0 };
	};

	// Ray tracing acceleration structure for one render stage, backed by tinybvh.
	// Triangles are given as a soup of 3 vertices per triangle, 4 floats per vertex (x, y, z, unused).
	class BRayTraceScene
	{
	public:
		static constexpr uint32_t FloatsPerTriangle = 12;

		BRayTraceScene();
		~BRayTraceScene();

		BRayTraceScene( const BRayTraceScene& ) = delete;
		BRayTraceScene& operator=( const BRayTraceScene& ) = delete;

		void addTriangles( const BArray< float >& triangleSoup );
		void build();

		// Finds the closest hit; safe to call from several threads once built.
		bool intersect( const BVec3f& orig, const BVec3f& dir, BRayHit& hit ) const;

	private:
		struct Impl;
		std::unique_ptr< Impl > m_impl;
	};
} // namespace bgl
