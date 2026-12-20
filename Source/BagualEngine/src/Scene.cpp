
// clang-format off
#include "Bagual.pch.h"
// clang-format on

#include "Scene.h"

#include "BagualEngine.h"
#include "Camera.h"
#include "CameraManager.h"
#include "GraphicsPlatform.h"
#include "Module.h"
#include "Viewport.h"
#include <obj_parse.h>

#include <bvh/v2/bvh.h>
#include <bvh/v2/default_builder.h>
#include <bvh/v2/thread_pool.h>
#include <bvh/v2/tri.h>

namespace bgl
{

	BArray< BArray< BTriangle< float > >* > BMeshComponent::g_meshComponentTriangles;
	BArray< BMeshComponent* > BMeshComponent::g_meshComponents;

	BNode::BNode( BScene* scene, BNode* parent, const char* name, BModule* owningModule )
		: BSceneObject( scene, name, owningModule )
	{
		m_parent = parent;

		if( m_module )
		{
			m_module->getNodes().add( this );
		}

		if( BSettings::isDebugFlagsSet( DBF_SceneConstruction ) )
		{
			std::cout << "BNode: " << getName() << std::endl;
		}
	}

	BNode::~BNode()
	{
		if( m_module )
		{
			m_module->getNodes().remove( this );
		}

		if( BSettings::isDebugFlagsSet( DBF_SceneConstruction ) )
		{
			std::cout << "~BNode: " << getName() << std::endl;
		}
	}

	BNode* BNode::getParent()
	{
		return m_parent;
	}

	BArray< BNode* > BNode::getChildren( const bool recursive ) const
	{
		if( recursive )
		{
			BArray< BNode* > allChildren{ m_children };
			for( const auto& node : m_children )
			{
				allChildren.add( node->getChildren( true ) );
			}
			return allChildren;
		}

		return m_children;
	}

	BArray< BComponent* > BNode::getComponents( bool recursive ) const
	{
		if( recursive )
		{
			const BArray< BNode* > childNodes = getChildren( true );
			BArray< BComponent* > allComponents = m_components;

			for( auto& childNode : childNodes )
			{
				allComponents.add( childNode->getComponents() );
			}

			return allComponents;
		}

		return m_components;
	}

	bool BNode::hasChildren() const
	{
		return m_children.size() > 0;
	}

	bool BNode::isVisible() const
	{
		const bool bModuleHidden = m_module ? m_module->isHidden() : false;
		const bool bHidden = !m_bHidden && !bModuleHidden;

		if( m_parent )
		{
			return m_parent->isVisible() && bHidden;
		}

		return bHidden;
	}

	void BNode::setHidden( bool bHidden )
	{
		if( m_bHidden != bHidden )
		{
			m_bHidden = bHidden;
			setSceneDirty();
		}
	}

	BTransform< float >& BNode::getTransform_mutable()
	{
		return m_transform;
	}

	const BTransform< float > BNode::getTransform() const
	{
		return m_transform;
	}

	const BVec3f BNode::getLocation() const
	{
		return m_transform.translation;
	}

	const BRotf BNode::getRotation() const
	{
		return m_transform.rotation;
	}

	const BVec3f BNode::getScale() const
	{
		return m_transform.scale;
	}

	void BNode::setTransform( const BTransform< float >& transform )
	{
		m_transform = transform;
	}

	void BNode::setLocation( const BVec3f& location )
	{
		m_transform.translation = location;
	}

	void BNode::setRotation( const BRotf& rotation )
	{
		m_transform.rotation = rotation;
	}

	void BNode::setScale( const BVec3f& scale )
	{
		m_transform.scale = scale;
	}

	void BNode::setParent( BNode* node )
	{
		if( m_parent )
		{
			m_parent->removeChild( this );
		}

		m_parent = node;

		if( m_parent )
		{
			node->addChild( this );
		}
	}

	void BNode::addChild( BNode* node )
	{
		m_children.add( node );
	}

	void BNode::removeChild( BNode* node )
	{
		m_children.remove( node );
	}

	BMeshComponent::BMeshComponent( BScene* scene, BNode* owner, BModule* module, const char* name, const char* assetPath )
		: BComponent( scene, owner, module, name )
		, m_showWireframe( false )
	{
		m_scene = scene;
		g_meshComponentTriangles.add( &m_meshData.triangles );
		g_meshComponents.add( this );
		if( assetPath )
		{
			loadMesh( assetPath );
			setSceneDirty();
		}
	}

	BMeshComponent::~BMeshComponent()
	{
		g_meshComponentTriangles.remove( &m_meshData.triangles );
		g_meshComponents.remove( this );
		setSceneDirty();
	}

	void BMeshComponent::addUniqueEdge( const BLine< BVec3f >& line )
	{
		auto& edges = m_meshData.edges;
		bool bUnique = true;
		for( auto* curEdge = edges.data(); curEdge < edges.data() + edges.size(); curEdge++ )
		{
			if( *curEdge == line )
			{
				bUnique = false;
				break;
			}
		}

		if( bUnique )
		{
			edges.emplace_back( line );
		}
	}

	void BMeshComponent::addUniqueTriEdges( const BTriangle< float >& tri )
	{
		auto& edges = m_meshData.edges;
		addUniqueEdge( BLine< BVec3f >( tri.v0, tri.v1 ) );
		addUniqueEdge( BLine< BVec3f >( tri.v0, tri.v2 ) );
		addUniqueEdge( BLine< BVec3f >( tri.v1, tri.v2 ) );
	}

	void BMeshComponent::loadMesh( const char* assetPath )
	{
		if( assetPath == nullptr )
		{
			BGL_LOG( "Got null asset path when loading mesh!" );
			return;
		}

		const objl::Loader triLoader( assetPath );

		m_rayTraceTriangles.clear();
		m_rayTraceTriangles.reserve( triLoader.LoadedIndices.size() * 4 );
		for( const unsigned index : triLoader.LoadedIndices )
		{
			const auto& position = triLoader.LoadedVertices[ index ].Position;
			m_rayTraceTriangles.push_back( position.X );
			m_rayTraceTriangles.push_back( position.Y );
			m_rayTraceTriangles.push_back( position.Z );
			m_rayTraceTriangles.push_back( 0.f );
		}
	}

	void BMeshComponent::addRayTraceTriangle( const BTriangle< float >& tri )
	{
		for( const BVec3f* v : { &tri.v0, &tri.v1, &tri.v2 } )
		{
			m_rayTraceTriangles.push_back( v->x );
			m_rayTraceTriangles.push_back( v->y );
			m_rayTraceTriangles.push_back( v->z );
			m_rayTraceTriangles.push_back( 0.f );
		}
	}

	bool BMeshComponent::getShowWireframe() const
	{
		return m_showWireframe;
	}

	bool& BMeshComponent::getShowWireframe_Mutable()
	{
		return m_showWireframe;
	}

	void BMeshComponent::setShowWireframe( const bool bValue )
	{
		if( m_showWireframe != bValue )
		{
			m_showWireframe = bValue;
			setSceneDirty();
		}
	}

	bgl::BArray< bgl::BTriangle< float > >& BMeshComponent::getTriangles()
	{
		return m_meshData.triangles;
	}

	void BMeshComponent::addTriangles( const BArray< BTriangle< float > >& triangles )
	{
		m_meshData.triangles.add( triangles );

		for( auto& tri : triangles )
		{
			addUniqueTriEdges( tri );
			addRayTraceTriangle( tri );
		}

		setSceneDirty();
	}

	BScene::BScene()
	{
		m_sceneRoot = std::make_unique< BNode >( this, nullptr, "Scene Root" );
	}

	BScene::~BScene()
	{
		for( const auto node : m_nodes )
		{
			delete node;
		}

		for( const auto component : m_components )
		{
			delete component;
		}

		for( const auto renderStage : renderStages )
		{
			delete renderStage;
		}
	}

	void BScene::update()
	{
		if( m_bDirty )
		{
			auto* renderStage = new BRenderStage();
			renderStages.add( renderStage );

			auto& edges = renderStage->edges;
			renderStage->rayTraceScene = std::make_unique< BRayTraceScene >();
			
			for( auto meshComp : BMeshComponent::g_meshComponents )
			{
				if( !meshComp )
				{
					continue;
				}

				if( !meshComp->isVisible() )
				{
					continue;
				}

				renderStage->rayTraceScene->addTriangles( meshComp->getRayTraceTriangles() );

				auto& compEdges = meshComp->getMeshData().edges;

				if( !meshComp->getShowWireframe() )
				{
					continue;
				}

				for( auto& compEdge : compEdges )
				{
					edges.emplace_back( BRenderStage::EdgeData{ compEdge, meshComp->getColor().getRGB() } );
				}
			}

			renderStage->rayTraceScene->build();

			renderStage->state = BRenderStage::State::Ready;
			m_bDirty = false;
		}

		// deleting unused render stages and their ray tracing scenes
		std::erase_if(
			static_cast< std::vector< BRenderStage* >& >( renderStages ),
			[]( const BRenderStage* rs )
			{
				if( rs->state != BRenderStage::State::Old )
				{
					return false;
				}
				delete rs;
				return true;
			} );
	}

	BRenderStage* BScene::getNextRenderStage()
	{
		BRenderStage* selectedRenderStage{ nullptr };

		// finds the latest ready render stage
		for( uint32_t i = 0; i < renderStages.size(); ++i )
		{
			if( renderStages[ i ]->state == BRenderStage::State::Ready )
			{
				selectedRenderStage = renderStages[ i ];
			}
		}

		// lets stick with the last Claimed if no ready one found
		if( !selectedRenderStage )
		{
			for( uint32_t i = 0; i < renderStages.size(); ++i )
			{
				if( renderStages[ i ]->state == BRenderStage::State::Claimed )
				{
					selectedRenderStage = renderStages[ i ];
				}
			}
		}
		else
		{
			// stagging the ready one
			selectedRenderStage->state = BRenderStage::State::Staged;

			// marking all staged ones as old
			for( uint32_t i = 0; i < renderStages.size(); ++i )
			{
				if( renderStages[ i ]->state != BRenderStage::State::Staged )
				{
					renderStages[ i ]->state = BRenderStage::State::Old;
				}
			}

			// finally claiming the one selected
			selectedRenderStage->state = BRenderStage::State::Claimed;
		}
		
		return selectedRenderStage;
	}

	BNode* BScene::addNode( const char* name /*= "None"*/ )
	{
		return addNode( m_sceneRoot.get(), name );
	}

	BNode* BScene::addNode( BNode* parent, const char* name /*= "None"*/ )
	{
		if( parent == nullptr )
		{
			return nullptr;
		}

		BModule* moduleContext = BEngine::Instance().getModuleContext();
		BNode* newNodePtr = new BNode( this, parent, name, moduleContext );
		m_nodes.push_back( newNodePtr );
		parent->addChild( newNodePtr );
		if( moduleContext )
		{
			moduleContext->getNodes().add( newNodePtr );
		}
		return newNodePtr;
	}

	void BScene::deleteNode( BNode* node )
	{
		if( node )
		{
			if( BNode* parentNode = node->getParent() )
			{
				parentNode->removeChild( node );
			}

			node->setParent( nullptr );

			BArray< BComponent* > allComponents = node->getComponents();

			const auto childNodes = node->getChildren( true );

			for( const auto childNode : childNodes )
			{
				allComponents.add( childNode->getComponents() );
				m_nodes.remove( childNode );
				delete childNode;
			}

			for( const auto component : allComponents )
			{
				m_components.remove( component );
				delete component;
			}

			m_nodes.remove( node );
		}
	}

	void BSceneObject::setSceneDirty() const
	{
		if( m_scene )
		{
			m_scene->setSceneDirty( true );
		}
	}

	BComponent::BComponent( BScene* scene, BNode* owner, BModule* module, const char* name )
		: BSceneObject( scene, name, module )
	{
		setOwner( owner );

		if( BSettings::isDebugFlagsSet( DBF_SceneConstruction ) )
		{
			std::cout << "BComponent: " << getName() << std::endl;
		}
	}

	bool BComponent::isVisible() const
	{
		if( m_module && m_module->isHidden() )
		{
			return false;
		}

		if( m_owner )
		{
			return m_owner->isVisible() && !m_bHidden;
		}

		return !m_bHidden;
	}

	void BComponent::setOwner( BNode* owner )
	{
		m_owner = owner;
	}

	BTransform< float >& BComponent::getTransform_mutable()
	{
		if( m_owner )
		{
			return m_owner->getTransform_mutable();
		}
		else
		{
			BGL_LOG( "Got null owner when returning mutable transform!" );
		}

		return m_dummyTransform;
	}

	BTransform< float > BComponent::getTransform() const
	{
		if( m_owner )
		{
			return m_owner->getTransform();
		}

		return BTransform< float >();
	}

	BVec3f BComponent::getLocation() const
	{
		return getTransform().translation;
	}

	BRotf BComponent::getRotation() const
	{
		return getTransform().rotation;
	}

	BVec3f BComponent::getScale() const
	{
		return getTransform().scale;
	}

	void BComponent::setTransform( const BTransform< float >& transform )
	{
		getTransform_mutable() = transform;
	}

	void BComponent::setLocation( const BVec3f& location )
	{
		getTransform_mutable().translation = location;
	}

	void BComponent::setRotation( const BRotf& rotation )
	{
		getTransform_mutable().rotation = rotation;
	}

	void BComponent::setScale( const BVec3f& scale )
	{
		getTransform_mutable().scale = scale;
	}

	BCameraComponent::BCameraComponent( BScene* scene, BNode* owner, BModule* module, const char* name, BViewport* viewport )
		: BComponent( scene, owner, module, name )
	{
		m_camera = new BCamera( viewport, this );
		BCameraManager::AddCamera( m_camera );
	}

	BCameraComponent::~BCameraComponent()
	{
		BCameraManager::RemoveCamera( m_camera );
		delete m_camera;
	}

	BViewport* BCameraComponent::getViewport() const
	{
		if( m_camera )
		{
			return m_camera->GetViewport();
		}

		return nullptr;
	}

	void BCameraComponent::setViewport( BViewport* viewport )
	{
		if( m_camera )
		{
			m_camera->SetViewport( viewport );
		}
	}

	BCamera* BCameraComponent::getCamera() const
	{
		return m_camera;
	}

} // namespace bgl