// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core>              // Linear algebra
//#include <Eigen/Geometry>

#include "scene_parser.h"

#include "vec_utils.h"
#include "camera.h" 
#include "light.h"
#include "material.h"
#include "object.h"
#include "Utils.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>

#define DegreesToRadians(x) ((FW_PI * x) / 180.0f)

using std::string, std::make_shared, std::make_unique;
using Eigen::Vector3f, Eigen::Vector3i, Eigen::DiagonalMatrix, Eigen::AngleAxis;

SceneParser::SceneParser( const string& filename )
{
	// initialize some reasonable default values
	background_color = Vector3f(0.5,0.5,0.5);
	ambient_light = Vector3f(0,0,0);
	num_lights = 0;

	// 2025: new glTF format support
	{
		string f = toLower(filename);
		if (std::filesystem::path(f).extension() == ".gltf")
		{
			loadFromGltf(filename);
			return;
		}
	}


	// parse the file
	assert(!filename.empty());
#ifdef WIN32
	setlocale(LC_CTYPE, ".65001");
#endif
	file = fopen(filename.c_str(), "r");
	if ( file == 0 )
	{
		::printf( "FATAL: Could not open %s!\n", filename.c_str() );
		exit(0);
	}

    // change into directory in order to access files relative to it.
    std::filesystem::path cwd = std::filesystem::current_path();  // save for later
    std::filesystem::path file_path = std::filesystem::path(filename).parent_path();
    std::filesystem::current_path(file_path);

	parseFile();
	fclose(file); 
	file = 0;

	// .. and change back.
    std::filesystem::current_path(cwd);

	// if no lights are specified, set ambient light to white
	// (do solid color ray casting)
	if (num_lights == 0)
	{
		::printf( "WARNING: No lights specified.  Setting ambient light to (1,1,1)\n");
		ambient_light = Vector3f(1,1,1);
	}
}

SceneParser::SceneParser()
{
	background_color = Vector3f(0.5, 0.5, 0.5);
	ambient_light = Vector3f(0, 0, 0);
}

SceneParser::~SceneParser()
{
}

// ====================================================================
// ====================================================================

void SceneParser::parseFile() {
	//
	// at the top level, the scene can have a camera, 
	// background color and a group of objects
	// (we add lights and other things in future assignments)
	//
	char token[MAX_PARSER_TOKEN_LENGTH];        
	while (getToken( token )) { 
		if (!strcmp(token, "OrthographicCamera")) {
			parseOrthographicCamera();
		} else if (!strcmp(token, "PerspectiveCamera")) {
			parsePerspectiveCamera();
		} else if (!strcmp(token, "Background")) {
			parseBackground();
		} else if (!strcmp(token, "Lights")) {
			parseLights();
		} else if (!strcmp(token, "Materials")) {
			parseMaterials();
		} else if (!strcmp(token, "Group")) {
			group = parseGroup();
		} else {
			::printf ("Unknown token in parseFile: '%s'\n", token);
			exit(0);
		}
	}
}

void SceneParser::parseOrthographicCamera()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	// read in the camera parameters
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "center"));
	Vector3f center = readVector3f();
	getToken( token ); assert (!strcmp(token, "direction"));
	Vector3f direction = readVector3f();
	getToken( token ); assert (!strcmp(token, "up"));
	Vector3f up = readVector3f();
	getToken( token ); assert (!strcmp(token, "size"));
	float size = readFloat();
	getToken( token ); assert (!strcmp(token, "}"));
	camera = make_shared<OrthographicCamera>(center,direction,up,size);
}


void SceneParser::parsePerspectiveCamera() {
	char token[MAX_PARSER_TOKEN_LENGTH];
	// read in the camera parameters
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "center"));
	Vector3f center = readVector3f();
	getToken( token ); assert (!strcmp(token, "direction"));
	Vector3f direction = readVector3f();
	getToken( token ); assert (!strcmp(token, "up"));
	Vector3f up = readVector3f();
	getToken( token ); assert (!strcmp(token, "angle"));
	float angle_degrees = readFloat();
    float angle_radians = angle_degrees * EIGEN_PI / 180.0f;
	getToken( token ); assert (!strcmp(token, "}"));
	camera = make_shared<PerspectiveCamera>(center,direction,up,angle_radians);
}

void SceneParser::parseBackground() {
	char token[MAX_PARSER_TOKEN_LENGTH];
	// read in the background color
	getToken( token ); assert (!strcmp(token, "{"));    
	while (1) {
		getToken( token ); 
		if (!strcmp(token, "}")) { 
			break;    
		} else if (!strcmp(token, "color")) {
			background_color = readVector3f();
		} else if (!strcmp(token, "ambientLight")) {
			ambient_light = readVector3f();
		} else {
			::printf ("Unknown token in parseBackground: '%s'\n", token);
			assert(0);
		}
	}
}

// ====================================================================
// ====================================================================

void SceneParser::parseLights()
{
    char token[MAX_PARSER_TOKEN_LENGTH];
    getToken(token);
    assert(!strcmp(token, "{"));

	// read in the number of objects
	getToken( token );
    assert(!strcmp(token, "numLights"));
	num_lights = readInt();
    lights.clear();

	// read in the objects
	int count = 0;
	while( count < num_lights )
	{
        getToken(token);
		if( !strcmp( token, "DirectionalLight" ) )
		{
            lights.push_back(parseDirectionalLight());
		}
		else if( !strcmp( token, "PointLight" ) )
		{
			lights.push_back(parsePointLight());
		}
		else
		{
			::printf( "Unknown token in parseLight: '%s'\n", token ); 
            exit(0);
		}     
		count++;
	}
	getToken( token );
	assert( !strcmp( token, "}" ) );
}


shared_ptr<Light> SceneParser::parseDirectionalLight()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "direction"));
	Vector3f direction = readVector3f();
	getToken( token ); assert (!strcmp(token, "color"));
	Vector3f color = readVector3f();
	getToken( token ); assert (!strcmp(token, "}"));
	return make_shared<DirectionalLight>(direction,color);
}

shared_ptr<Light> SceneParser::parsePointLight()
{
	char token[ MAX_PARSER_TOKEN_LENGTH ];
	getToken( token );
	assert( !strcmp( token, "{" ) );
	getToken( token );
	assert( !strcmp( token, "position" ) );
	Vector3f position = readVector3f();
	getToken( token );
	assert( !strcmp( token, "color" ) );
	Vector3f color = readVector3f();
	Vector3f att( 1, 0, 0 );
	getToken( token ); 
	if( !strcmp( token, "attenuation" ) )
	{
		att[0] = readFloat();
		att[1] = readFloat();
		att[2] = readFloat();
		getToken(token); 
	} 
	assert( !strcmp( token, "}" ) );

	return make_shared<PointLight>( position, color, att[0], att[1], att[2] );
}

void SceneParser::parseMaterials() {
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken( token ); assert (!strcmp(token, "{"));
	// read in the number of objects
	getToken( token ); assert (!strcmp(token, "numMaterials"));
	int num_materials = readInt();
    materials.clear();
	// read in the objects
	int count = 0;
	while (count < num_materials) {
		getToken( token ); 
		if( !strcmp( token, "Material" ) ||
			!strcmp( token, "PhongMaterial" ) )
		{
            materials.push_back(parsePhongMaterial());
		}
		else if( !strcmp( token, "Checkerboard" ) )
		{
            materials.push_back(parseCheckerboard(count));
		}
		else
		{
			::printf ("Unknown token in parseMaterial: '%s'\n", token); 
			exit(0);
		}
		count++;
	}
	getToken( token ); assert (!strcmp(token, "}"));
}    


shared_ptr<Material> SceneParser::parsePhongMaterial()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	Vector3f diffuseColor(1,1,1);
	Vector3f specularColor(0,0,0);
	float exponent = 1;
	Vector3f reflectiveColor(0,0,0);
	Vector3f transparentColor(0,0,0);
	float indexOfRefraction = 1;
	char* texture = nullptr;
	int mipmap = 0;
	int linearInterp = 0;
	getToken(token); assert (!strcmp(token, "{"));
	while (1) {
		getToken(token); 
		if (!strcmp(token, "diffuseColor")) {
			diffuseColor = readVector3f();
		} else if (!strcmp(token, "specularColor")) {
			specularColor = readVector3f();
		} else if  (!strcmp(token, "exponent")) {
			exponent = readFloat();
		} else if (!strcmp(token, "reflectiveColor")) {
			reflectiveColor = readVector3f();
		} else if (!strcmp(token, "transparentColor")) {
			transparentColor = readVector3f();
		} else if (!strcmp(token, "indexOfRefraction")) {
			indexOfRefraction = readFloat();
		} else if (!strcmp(token, "texture")) {
			getToken(token); 
			texture = new char[strlen(token)+2];
			strcpy(texture,token);
		} else if (!strcmp(token, "mipmap")) {
			mipmap = 1;
		} else if (!strcmp(token, "linearInterpolation")) {
			linearInterp = 1;
			::printf ("LINEAR\n");
		} else {
			assert (!strcmp(token, "}"));
			break;
		}
	}
    shared_ptr<Material> answer = make_shared<PhongMaterial>(
        diffuseColor, specularColor, exponent,
        reflectiveColor, transparentColor, indexOfRefraction, texture);

	return answer;
}

shared_ptr<Material> SceneParser::parseCheckerboard(int count)
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken(token); assert (!strcmp(token, "{"));
	Matrix4f matrix;
	matrix.setIdentity();
	getToken(token); 
	if (!strcmp(token, "Transform")) {
		getToken(token); assert (!strcmp(token, "{"));
		parseMatrixHelper(matrix,token);
		assert (!strcmp(token, "}"));
		getToken(token); 
	}
	assert (!strcmp(token, "materialIndex"));
	int m1 = readInt();
	assert (m1 >= 0 && m1 < count);
	getToken(token); assert (!strcmp(token, "materialIndex"));
	int m2 = readInt();
	assert (m2 >= 0 && m2 < count);
	getToken(token); assert (!strcmp(token, "}"));
    return make_shared<Checkerboard>(matrix, materials[m1], materials[m2]);
}

shared_ptr<ObjectBase> SceneParser::parseObject(char token[MAX_PARSER_TOKEN_LENGTH])
{
	if (!strcmp(token, "Group")) {
		return parseGroup();
	} else if (!strcmp(token, "Sphere")) {
        return parseSphere();
	} else if (!strcmp(token, "Plane")) {
        return parsePlane();
	} else if (!strcmp(token, "Triangle")) {
        return parseTriangle();
	} else if (!strcmp(token, "TriangleMesh")) {
        return parseTriangleMesh();
	} else if (!strcmp(token, "Transform")) {
        return parseTransform();
	} else {
		::printf ("Unknown token in parseObject: '%s'\n", token);
		exit(0);
	}
}

shared_ptr<GroupObject> SceneParser::parseGroup()
{
	//
	// each group starts with an integer that specifies
	// the number of objects in the group
	//
	// the material index sets the material of all objects which follow,
	// until the next material index (scoping for the materials is very
	// simple, and essentially ignores any tree hierarchy)
	//
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken( token ); assert (!strcmp(token, "{"));

	// read in the number of objects
	getToken( token ); assert (!strcmp(token, "numObjects"));
	int num_objects = readInt();

	shared_ptr<GroupObject> answer = make_shared<GroupObject>();

	// read in the objects
	int count = 0;
	while (num_objects > count) {
		getToken( token ); 
		if (!strcmp(token, "MaterialIndex")) {
			// change the current material
			int index = readInt();
			assert (index >= 0 && index <= getNumMaterials());
			current_material = getMaterial(index);
		} else {
			auto object = parseObject(token);
			assert(object);
			answer->insert(object);
			count++;
		}
	}
	getToken( token ); assert (!strcmp(token, "}"));
	
	// return the group
	return answer;
}

// ====================================================================
// ====================================================================

shared_ptr<SphereObject> SceneParser::parseSphere()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "center"));
	Vector3f center = readVector3f();
	getToken( token ); assert (!strcmp(token, "radius"));
	float radius = readFloat();
	getToken( token ); assert (!strcmp(token, "}"));
	assert (current_material != nullptr);
	return make_shared<SphereObject>(center,radius,current_material);
}


shared_ptr<PlaneObject> SceneParser::parsePlane()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "normal"));
	Vector3f normal = readVector3f();
	getToken( token ); assert (!strcmp(token, "offset"));
	float offset = readFloat();
	getToken( token ); assert (!strcmp(token, "}"));
	assert (current_material != nullptr);
    return make_shared<PlaneObject>(normal, offset, current_material);
}

#if 0
TriangleObject* SceneParser::parseTriangle() {
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken(token); assert (!strcmp(token, "{"));
	getToken(token); 
	assert (!strcmp(token, "vertex0"));
	Vector3f v0 = readVector3f();
	getToken(token); 
	assert (!strcmp(token, "vertex1"));
	Vector3f v1 = readVector3f();
	getToken(token); 
	assert (!strcmp(token, "vertex2"));
	Vector3f v2 = readVector3f();
	getToken(token); assert (!strcmp(token, "}"));
	assert (current_material != nullptr);
	return new TriangleObject(v0,v1,v2,current_material);
}
#endif

shared_ptr<TriangleObject> SceneParser::parseTriangle()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	getToken(token); assert (!strcmp(token, "{"));
	Vector2f t0( 0, 0 );
	Vector2f t1( 0, 0 );
	Vector2f t2( 0, 0 );
	getToken(token); 
	if (!strcmp(token, "textCoord0")) { t0 = readVector2f(); getToken(token); }
	assert (!strcmp(token, "vertex0"));
	Vector3f v0 = readVector3f();
	getToken(token); 
	if (!strcmp(token, "textCoord1")) { t1 = readVector2f(); getToken(token); }
	assert (!strcmp(token, "vertex1"));
	Vector3f v1 = readVector3f();
	getToken(token); 
	if (!strcmp(token, "textCoord2")) { t2 = readVector2f(); getToken(token); }
	assert (!strcmp(token, "vertex2"));
	Vector3f v2 = readVector3f();
	getToken(token); assert(!strcmp(token, "}"));
	assert (current_material != nullptr);
    return make_shared<TriangleObject>(v0, v1, v2, current_material);
}

shared_ptr<GroupObject> SceneParser::parseTriangleMesh()
{
	char token[MAX_PARSER_TOKEN_LENGTH];
	char filename[MAX_PARSER_TOKEN_LENGTH];
	// get the filename
	getToken( token ); assert (!strcmp(token, "{"));
	getToken( token ); assert (!strcmp(token, "obj_file"));
	getToken(filename); 
	getToken( token ); assert (!strcmp(token, "}"));
	const char *ext = &filename[strlen(filename)-4];
	assert(!strcmp(ext,".obj"));
	// read it once, get counts
	FILE *mesh_file = fopen(filename,"r");
	assert (mesh_file != nullptr);
	int fcount = 0;
    vector<Vector3f> vertices;
    vector<Vector3i> faces;
	while (1) {
		int c = fgetc(mesh_file);
		if (c == EOF)
        {
            break;
		}
        else if (c == 'v' && fgetc(mesh_file)!='n')
        {
			assert(fcount == 0);
            float v0,v1,v2;
            fscanf(mesh_file, "%f %f %f", &v0, &v1, &v2);
            vertices.push_back(Vector3f(v0, v1, v2));
		}
        else if (c == 'f')
        {
			int f0, f1, f2, t1, t2, t3;
            fscanf(mesh_file, "%d//%d %d//%d %d//%d", &f0, &t1, &f1, &t2, &f2, &t3);
            faces.push_back(Vector3i(f0-1, f1-1, f2-1));
			fcount++; 
		} // otherwise, must be whitespace
	}
	fclose(mesh_file);

	// load the whole model as a single preview model instead of dealing with each triangle separately
    auto trimesh = make_unique<GroupObject>();

    for (size_t i = 0; i < faces.size(); ++i)
    {
        const Vector3f& v0 = vertices[faces[i][0]];
        const Vector3f& v1 = vertices[faces[i][1]];
        const Vector3f& v2 = vertices[faces[i][2]];
        trimesh->insert(make_shared<TriangleObject>(v0, v1, v2, current_material));
    }

    return trimesh;
	
	// read it again, save it
	//mesh_file = fopen(filename,"r");
	//assert (mesh_file != nullptr);
	//int new_vcount = 0; int new_fcount = 0;
	//while (1) {
	//	int c = fgetc(mesh_file);
	//	if (c == EOF) { break;
	//	}else if (c == 'v' && fgetc(mesh_file) != 'n') {
	//		assert(new_fcount == 0); float v0,v1,v2;
	//		fscanf (mesh_file,"%f %f %f",&v0,&v1,&v2);
	//		verts[new_vcount] = Vector3f(v0,v1,v2);
	//		new_vcount++; 
	//	} else if (c == 'f') {
	//		assert (vcount == new_vcount);
	//		int f0,f1,f2, t1, t2, t3;
	//		fscanf (mesh_file,"%d//%d %d//%d %d//%d",&f0,&t1,&f1,&t2,&f2,&t3);
	//		// indexed starting at 1...
	//		assert (f0 > 0 && f0 <= vcount);
	//		assert (f1 > 0 && f1 <= vcount);
	//		assert (f2 > 0 && f2 <= vcount);
	//		assert (current_material != nullptr);
	//		auto t = new TriangleObject(verts[f0-1], verts[f1-1], verts[f2-1], current_material);
	//		answer->insert(t);
	//		new_fcount++; 
	//	} // otherwise, must be whitespace
	//}
	//delete [] verts;
	//assert (fcount == new_fcount);
	//assert (vcount == new_vcount);
	//fclose(mesh_file);
	//return answer;
}

shared_ptr<TransformObject> SceneParser::parseTransform()
{
  char token[MAX_PARSER_TOKEN_LENGTH];
  Matrix4f matrix;
  matrix.setIdentity();
  // opening brace
  getToken(token); assert (!strcmp(token, "{"));
  // the matrix
  parseMatrixHelper(matrix,token);
  // the ObjectBase
  shared_ptr<ObjectBase> object = parseObject(token);
  assert(object != nullptr);
  // closing brace
  getToken(token); assert (!strcmp(token, "}"));
  return make_shared<TransformObject>(matrix, object);
}

void SceneParser::parseMatrixHelper( Matrix4f& matrix, char token[ MAX_PARSER_TOKEN_LENGTH ] )
{
	while( true )
	{
		getToken( token );
		if( !strcmp( token, "Scale" ) )
		{
			Vector3f s = readVector3f();
			//matrix = matrix * Matrix4f::scale( Vector3f( s[0], s[1], s[2] ) );
            matrix = matrix * DiagonalMatrix<float, 4>(Vector4f(s[0], s[1], s[2], 1.0f));
		}
		else if( !strcmp( token, "UniformScale" ) )
		{
			float s = readFloat();
			//matrix = matrix * Matrix4f::scale( Vector3f( s, s, s ) );
            matrix = matrix * DiagonalMatrix<float, 4>(Vector4f(s, s, s, 1.0f));
        }
		else if( !strcmp( token, "Translate" ) )
		{
			//matrix = matrix * Matrix4f::translate( readVector3f() );
            Matrix4f T = Matrix4f::Identity();
            T.block(0, 3, 3, 1) = readVector3f();
            matrix = matrix * T;
		}
		else if( !strcmp( token,"XRotate" ) )
		{
			//matrix = matrix * VecUtils::rotate( Vector3f( 1.0f, 0.0f, 0.0f ), DegreesToRadians( readFloat() ) );
            AngleAxis<float> RotX(readFloat() * EIGEN_PI / 180.0f, Vector3f(1.0f, 0.0f, 0.0f));
            Matrix4f R = Matrix4f::Identity();
            R.block(0, 0, 3, 3) = Matrix3f(RotX);
            matrix = matrix * R;
		}
		else if( !strcmp( token,"YRotate" ) )
		{
			//matrix = matrix * VecUtils::rotate( Vector3f( 0.0f, 1.0f, 0.0f ), DegreesToRadians( readFloat() ) );
            AngleAxis<float> RotY(readFloat() * EIGEN_PI / 180.0f, Vector3f(0.0f, 1.0f, 0.0f));
            Matrix4f R = Matrix4f::Identity();
            R.block(0, 0, 3, 3) = Matrix3f(RotY);
            matrix = matrix * R;
		}
		else if( !strcmp( token,"ZRotate") )
		{
			//matrix = matrix * VecUtils::rotate( Vector3f( 0.0f, 0.0f, 1.0f ), DegreesToRadians( readFloat() ) );
            AngleAxis<float> RotZ(readFloat() * EIGEN_PI / 180.0f, Vector3f(0.0f, 0.0f, 1.0f));
            Matrix4f R = Matrix4f::Identity();
            R.block(0, 0, 3, 3) = Matrix3f(RotZ);
            matrix = matrix * R;
		}
		else if( !strcmp( token,"Rotate" ) )
		{
			getToken( token );
			assert( !strcmp( token, "{" ) );
			Vector3f axis = readVector3f();
			float degrees = readFloat();
            float radians = degrees * EIGEN_PI / 180.0f; // DegreesToRadians(degrees);
            AngleAxis<float> Rot(radians, axis);
            Matrix4f R = Matrix4f::Identity();
            R.block(0, 0, 3, 3) = Matrix3f(Rot);
            matrix = matrix * R;
            //matrix = matrix * VecUtils::rotate(axis,radians);
			getToken( token );
			assert( !strcmp( token, "}" ) );
		}
		else if( !strcmp( token, "Matrix" ) )
		{
            Matrix4f matrix2 = Matrix4f::Identity();
			getToken( token );
			assert( !strcmp( token, "{" ) );

			for (int j = 0; j < 4; j++)
			{
				for (int i = 0; i < 4; i++)
				{
					float v = readFloat();
					matrix2( i, j ) = v; 
				} 
			}

			getToken( token );
			assert (!strcmp(token, "}"));

			matrix = matrix2 * matrix;
		}
		else
		{
			// otherwise this must be the thing to transform
			break;
		}
	}
}

int SceneParser::getToken(char token[MAX_PARSER_TOKEN_LENGTH]) {
	// for simplicity, tokens must be separated by whitespace
	assert (file != nullptr);
	int success = fscanf(file,"%s ",token);
	if (success == EOF) {
		token[0] = '\0';
		return 0;
	}
	return 1;
}


Vector3f SceneParser::readVector3f() {
	float x,y,z;
	int count = fscanf(file,"%f %f %f",&x,&y,&z);
	if (count != 3) {
		::printf ("Error trying to read 3 floats to make a Vector3f\n");
		assert (0);
	}
	return Vector3f(x,y,z);
}


Vector2f SceneParser::readVector2f() {
	float u,v;
	int count = fscanf(file,"%f %f",&u,&v);
	if (count != 2) {
		::printf ("Error trying to read 2 floats to make a Vector2f\n");
		assert (0);
	}
	return Vector2f(u,v);
}


float SceneParser::readFloat() {
	float answer;
	int count = fscanf(file,"%f",&answer);
	if (count != 1) {
		::printf ("Error trying to read 1 float\n");
		assert (0);
	}
	return answer;
}


int SceneParser::readInt() {
	int answer;
	int count = fscanf(file,"%d",&answer);
	if (count != 1) {
		::printf ("Error trying to read 1 int\n");
		assert (0);
	}
	return answer;
}


// ====================================================================
// glTF Serialization
// ====================================================================

#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <map>
#include <set>
#include <functional>
#include <cmath>
#include "camera.h"
#include "light.h"
#include "object.h"

using json = nlohmann::json;

namespace {
    // Extension names
    constexpr const char* EXT_SPHERE_PRIMITIVE = "AALTOGFX_Sphere_primitive";
    constexpr const char* EXT_PLANE_PRIMITIVE = "AALTOGFX_Plane_primitive";
    constexpr const char* EXT_BACKGROUND = "AALTOGFX_background";
    constexpr const char* EXT_PHONG_MATERIAL = "AALTOGFX_phong_material";
    constexpr const char* EXT_LIGHT_ATTENUATION = "AALTOGFX_light_attenuation";
    
    // Helper: Compute 4x4 camera transform matrix from center, direction, up
    // glTF cameras look down -Z axis, with +Y up in their local space
    Matrix4f computeCameraMatrix(const Vector3f& center, const Vector3f& direction, const Vector3f& up) {
        // Build camera coordinate frame
        Vector3f forward = direction.normalized();
        Vector3f right = forward.cross(up).normalized();
        Vector3f camera_up = right.cross(forward).normalized();
        
        // glTF cameras look down -Z axis, so negate the forward direction
        Matrix4f mat = Matrix4f::Identity();
        mat.block<3, 1>(0, 0) = right;           // X axis
        mat.block<3, 1>(0, 1) = camera_up;       // Y axis  
        mat.block<3, 1>(0, 2) = -forward;        // Z axis (negated)
        mat.block<3, 1>(0, 3) = center;          // Translation
        
        return mat;
    }
    
    // Helper: Convert Phong material parameters to approximate PBR values
    json phongToPbr(const PhongMaterial* phong) {
        json pbr;
        
        // Base color from diffuse
        Vector3f diffuse = phong->diffuse_color(Vector3f::Zero());
        pbr["baseColorFactor"] = json::array({diffuse.x(), diffuse.y(), diffuse.z(), 1.0f});
        
        // Approximate roughness from Phong exponent (inverse relationship)
        float roughness = std::sqrt(2.0f / (phong->exponent() + 2.0f));
        roughness = std::max(0.01f, std::min(1.0f, roughness));
        
        // Approximate metallic from reflective color
        Vector3f reflective = phong->reflective_color(Vector3f::Zero());
        float metallic = (reflective.x() + reflective.y() + reflective.z()) / 3.0f;
        metallic = std::max(0.0f, std::min(1.0f, metallic));
        
        pbr["metallicFactor"] = metallic;
        pbr["roughnessFactor"] = roughness;
        
        return pbr;
    }
    
    // Helper: Compute rotation matrix that rotates from_dir to to_dir
    Matrix4f computeDirectionMatrix(const Vector3f& direction) {
        // glTF directional lights emit in -Z direction
        // We need to rotate -Z to point in 'direction'
        Vector3f target = direction.normalized();
        Vector3f default_dir(0, 0, -1);
        
        // If direction is already -Z, return identity
        if ((target - default_dir).norm() < 1e-6f) {
            return Matrix4f::Identity();
        }
        
        // If direction is opposite to -Z, rotate 180 degrees around X
        if ((target + default_dir).norm() < 1e-6f) {
            Matrix4f mat = Matrix4f::Identity();
            mat(1, 1) = -1;
            mat(2, 2) = -1;
            return mat;
        }
        
        // General case: compute rotation axis and angle
        Vector3f axis = default_dir.cross(target).normalized();
        float cos_angle = default_dir.dot(target);
        float angle = std::acos(cos_angle);
        
        // Rodrigues' rotation formula
        Matrix3f K;
        K << 0, -axis.z(), axis.y(),
             axis.z(), 0, -axis.x(),
             -axis.y(), axis.x(), 0;
        
        Matrix3f rot = Matrix3f::Identity() + std::sin(angle) * K + (1.0f - cos_angle) * K * K;
        
        Matrix4f mat = Matrix4f::Identity();
        mat.block<3, 3>(0, 0) = rot;
        return mat;
    }
}

void SceneParser::serializeToGltf(const std::string& output_path) const {
    std::cout << "Starting glTF serialization..." << std::endl;
    std::cout << "  Camera: " << (camera ? "present" : "null") << std::endl;
    std::cout << "  Lights: " << num_lights << std::endl;
    std::cout << "  Materials: " << materials.size() << std::endl;
    std::cout << "  Group: " << (group ? "present" : "null") << std::endl;
    
    json gltf;
    
    // Asset info
    gltf["asset"] = {
        {"version", "2.0"},
        {"generator", "CS-C3100 Assignment 5 glTF Exporter"}
    };
    
    // Track which extensions are used
    std::set<std::string> extensions_used;
    
    // Materials array
    gltf["materials"] = json::array();
    std::map<shared_ptr<Material>, int> material_to_index;
    
    for (size_t i = 0; i < materials.size(); ++i) {
        material_to_index[materials[i]] = (int)i;
        
        // Try to cast to PhongMaterial
        auto phong = std::dynamic_pointer_cast<PhongMaterial>(materials[i]);
        if (phong) {
            json mat;
            mat["name"] = "Material_" + std::to_string(i);
            mat["pbrMetallicRoughness"] = phongToPbr(phong.get());
            
            // Store original Phong parameters in extension
            json phong_ext;
            Vector3f diffuse = phong->diffuse_color(Vector3f::Zero());
            Vector3f specular = phong->specular_color();
            Vector3f reflective = phong->reflective_color(Vector3f::Zero());
            Vector3f transparent = phong->transparent_color(Vector3f::Zero());
            
            phong_ext["diffuseColor"] = json::array({diffuse.x(), diffuse.y(), diffuse.z()});
            phong_ext["specularColor"] = json::array({specular.x(), specular.y(), specular.z()});
            phong_ext["exponent"] = phong->exponent();
            phong_ext["reflectiveColor"] = json::array({reflective.x(), reflective.y(), reflective.z()});
            phong_ext["transparentColor"] = json::array({transparent.x(), transparent.y(), transparent.z()});
            phong_ext["indexOfRefraction"] = phong->refraction_index(Vector3f::Zero());
            
            mat["extensions"][EXT_PHONG_MATERIAL] = phong_ext;
            extensions_used.insert(EXT_PHONG_MATERIAL);
            
            gltf["materials"].push_back(mat);
            
            std::cout << "  Material " << i << ": Phong (diffuse=" 
                      << diffuse.transpose() << ", exponent=" << phong->exponent() << ")" << std::endl;
        }
    }
    
    // Nodes array
    gltf["nodes"] = json::array();
    int node_index = 0;
    
    // Camera node
    int camera_node_index = -1;
    if (camera) {
        json cam_node;
        cam_node["name"] = "Camera";
        cam_node["camera"] = 0;  // Reference to cameras[0]
        
        // Compute camera transform matrix
        Matrix4f cam_matrix = computeCameraMatrix(
            camera->getCenter(),
            camera->getDirection(),
            camera->getUp()
        );
        
        // Store as column-major array (glTF format)
        json matrix_array = json::array();
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                matrix_array.push_back(cam_matrix(row, col));
            }
        }
        cam_node["matrix"] = matrix_array;
        
        gltf["nodes"].push_back(cam_node);
        camera_node_index = node_index++;
        
        std::cout << "  Camera node " << camera_node_index << ": " << camera->getType() << std::endl;
    }
    
    // Light nodes
    std::vector<int> light_node_indices;
    gltf["extensions"]["KHR_lights_punctual"]["lights"] = json::array();
    
    for (int i = 0; i < num_lights; ++i) {
        auto light = lights[i];
        
        // Try DirectionalLight
        auto dir_light = std::dynamic_pointer_cast<DirectionalLight>(light);
        if (dir_light) {
            json light_def;
            light_def["type"] = "directional";
            Vector3f intensity = dir_light->intensity();
            light_def["color"] = json::array({intensity.x(), intensity.y(), intensity.z()});
            float avg_intensity = (intensity.x() + intensity.y() + intensity.z()) / 3.0f;
            light_def["intensity"] = avg_intensity;
            light_def["name"] = "DirectionalLight_" + std::to_string(i);
            
            gltf["extensions"]["KHR_lights_punctual"]["lights"].push_back(light_def);
            
            // Create node for this light
            json light_node;
            light_node["name"] = "DirectionalLight_Node_" + std::to_string(i);
            light_node["extensions"]["KHR_lights_punctual"]["light"] = i;
            
            // Compute rotation matrix to align -Z with light direction
            Vector3f direction = dir_light->direction();
            Matrix4f light_matrix = computeDirectionMatrix(direction);
            
            // Store as column-major array
            json matrix_array = json::array();
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    matrix_array.push_back(light_matrix(row, col));
                }
            }
            light_node["matrix"] = matrix_array;
            
            gltf["nodes"].push_back(light_node);
            light_node_indices.push_back(node_index++);
            extensions_used.insert("KHR_lights_punctual");
            
            std::cout << "  Light " << i << ": Directional (dir=" << direction.transpose() << ")" << std::endl;
            continue;
        }
        
        // Try PointLight
        auto point_light = std::dynamic_pointer_cast<PointLight>(light);
        if (point_light) {
            json light_def;
            light_def["type"] = "point";
            Vector3f intensity = point_light->intensity();
            light_def["color"] = json::array({intensity.x(), intensity.y(), intensity.z()});
            float avg_intensity = (intensity.x() + intensity.y() + intensity.z()) / 3.0f;
            light_def["intensity"] = avg_intensity;
            light_def["range"] = 1000.0f;  // Large range
            light_def["name"] = "PointLight_" + std::to_string(i);
            
            // Store attenuation in extension
            json atten_ext;
            atten_ext["constant"] = point_light->constant_attenuation();
            atten_ext["linear"] = point_light->linear_attenuation();
            atten_ext["quadratic"] = point_light->quadratic_attenuation();
            light_def["extensions"][EXT_LIGHT_ATTENUATION] = atten_ext;
            extensions_used.insert(EXT_LIGHT_ATTENUATION);
            
            gltf["extensions"]["KHR_lights_punctual"]["lights"].push_back(light_def);
            
            // Create node for this light
            json light_node;
            light_node["name"] = "PointLight_Node_" + std::to_string(i);
            light_node["extensions"]["KHR_lights_punctual"]["light"] = i;
            
            // Set translation to light position
            Vector3f pos = point_light->position();
            light_node["translation"] = json::array({pos.x(), pos.y(), pos.z()});
            
            gltf["nodes"].push_back(light_node);
            light_node_indices.push_back(node_index++);
            extensions_used.insert("KHR_lights_punctual");
            
            std::cout << "  Light " << i << ": Point (pos=" << pos.transpose() << ")" << std::endl;
            continue;
        }
    }
    
    // Binary buffer data for geometry
    std::vector<uint8_t> binary_data;
    gltf["meshes"] = json::array();
    gltf["buffers"] = json::array();
    gltf["bufferViews"] = json::array();
    gltf["accessors"] = json::array();
    int mesh_count = 0;
    int buffer_view_count = 0;
    int accessor_count = 0;
    
    // Helper lambda: serialize an object recursively
    std::function<int(shared_ptr<ObjectBase>, const std::string&, int)> serializeObject;
    serializeObject = [&](shared_ptr<ObjectBase> obj, const std::string& name_prefix, int obj_index) -> int {
        if (!obj) return -1;
        
        // Try TransformObject
        auto transform = std::dynamic_pointer_cast<TransformObject>(obj);
        if (transform) {
            json transform_node;
            transform_node["name"] = name_prefix + "_Transform_" + std::to_string(obj_index);
            
            // Store matrix as column-major array
            Matrix4f mat = transform->matrix();
            json matrix_array = json::array();
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    matrix_array.push_back(mat(row, col));
                }
            }
            transform_node["matrix"] = matrix_array;
            
            // Recursively serialize child
            int child_idx = serializeObject(transform->object(), name_prefix, obj_index);
            if (child_idx >= 0) {
                transform_node["children"] = json::array({child_idx});
            }
            
            gltf["nodes"].push_back(transform_node);
            int this_index = node_index++;
            std::cout << "  Transform " << obj_index << ": node=" << this_index << std::endl;
            return this_index;
        }
        
        // Try SphereObject
        auto sphere = std::dynamic_pointer_cast<SphereObject>(obj);
        if (sphere) {
            json sphere_node;
            sphere_node["name"] = name_prefix + "_Sphere_" + std::to_string(obj_index);
            
            // Add sphere primitive extension
            json sphere_ext;
            Vector3f center = sphere->center();
            sphere_ext["center"] = json::array({center.x(), center.y(), center.z()});
            sphere_ext["radius"] = sphere->radius();
            
            // Material reference
            if (sphere->material()) {
                auto it = material_to_index.find(sphere->material());
                if (it != material_to_index.end()) {
                    sphere_ext["material"] = it->second;
                }
            }
            
            sphere_node["extensions"][EXT_SPHERE_PRIMITIVE] = sphere_ext;
            extensions_used.insert(EXT_SPHERE_PRIMITIVE);
            
            gltf["nodes"].push_back(sphere_node);
            int this_index = node_index++;
            std::cout << "  Sphere " << obj_index << ": center=" << center.transpose() 
                      << ", radius=" << sphere->radius() << std::endl;
            return this_index;
        }
        
        // Try PlaneObject
        auto plane = std::dynamic_pointer_cast<PlaneObject>(obj);
        if (plane) {
            json plane_node;
            plane_node["name"] = name_prefix + "_Plane_" + std::to_string(obj_index);
            
            // Add plane primitive extension
            json plane_ext;
            Vector3f normal = plane->normal();
            plane_ext["normal"] = json::array({normal.x(), normal.y(), normal.z()});
            plane_ext["offset"] = plane->offset();
            
            // Material reference
            if (plane->material()) {
                auto it = material_to_index.find(plane->material());
                if (it != material_to_index.end()) {
                    plane_ext["material"] = it->second;
                }
            }
            
            plane_node["extensions"][EXT_PLANE_PRIMITIVE] = plane_ext;
            extensions_used.insert(EXT_PLANE_PRIMITIVE);
            
            gltf["nodes"].push_back(plane_node);
            int this_index = node_index++;
            std::cout << "  Plane " << obj_index << ": normal=" << normal.transpose() 
                      << ", offset=" << plane->offset() << std::endl;
            return this_index;
        }
        
        // Try TriangleObject
        auto triangle = std::dynamic_pointer_cast<TriangleObject>(obj);
        if (triangle) {
            // Create mesh with single triangle primitive
            json mesh;
            mesh["name"] = name_prefix + "_Triangle_Mesh_" + std::to_string(obj_index);
            
            // Get vertices
            Vector3f v0 = triangle->vertex(0);
            Vector3f v1 = triangle->vertex(1);
            Vector3f v2 = triangle->vertex(2);
            
            // Write vertices to binary buffer (aligned to 4 bytes)
            size_t vertex_offset = binary_data.size();
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v0.x()), reinterpret_cast<const uint8_t*>(&v0.x()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v0.y()), reinterpret_cast<const uint8_t*>(&v0.y()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v0.z()), reinterpret_cast<const uint8_t*>(&v0.z()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v1.x()), reinterpret_cast<const uint8_t*>(&v1.x()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v1.y()), reinterpret_cast<const uint8_t*>(&v1.y()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v1.z()), reinterpret_cast<const uint8_t*>(&v1.z()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v2.x()), reinterpret_cast<const uint8_t*>(&v2.x()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v2.y()), reinterpret_cast<const uint8_t*>(&v2.y()) + sizeof(float));
            binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v2.z()), reinterpret_cast<const uint8_t*>(&v2.z()) + sizeof(float));
            
            // Create buffer view for positions
            json pos_view;
            pos_view["buffer"] = 0;
            pos_view["byteOffset"] = vertex_offset;
            pos_view["byteLength"] = 9 * sizeof(float);
            pos_view["target"] = 34962;  // ARRAY_BUFFER
            gltf["bufferViews"].push_back(pos_view);
            int pos_view_idx = buffer_view_count++;
            
            // Create accessor for positions
            json pos_accessor;
            pos_accessor["bufferView"] = pos_view_idx;
            pos_accessor["byteOffset"] = 0;
            pos_accessor["componentType"] = 5126;  // FLOAT
            pos_accessor["count"] = 3;
            pos_accessor["type"] = "VEC3";
            pos_accessor["min"] = json::array({
                std::min({v0.x(), v1.x(), v2.x()}),
                std::min({v0.y(), v1.y(), v2.y()}),
                std::min({v0.z(), v1.z(), v2.z()})
            });
            pos_accessor["max"] = json::array({
                std::max({v0.x(), v1.x(), v2.x()}),
                std::max({v0.y(), v1.y(), v2.y()}),
                std::max({v0.z(), v1.z(), v2.z()})
            });
            gltf["accessors"].push_back(pos_accessor);
            int pos_accessor_idx = accessor_count++;
            
            // Create mesh primitive
            json primitive;
            primitive["attributes"]["POSITION"] = pos_accessor_idx;
            primitive["mode"] = 4;  // TRIANGLES
            
            // Material reference
            if (triangle->material()) {
                auto it = material_to_index.find(triangle->material());
                if (it != material_to_index.end()) {
                    primitive["material"] = it->second;
                }
            }
            
            mesh["primitives"] = json::array({primitive});
            gltf["meshes"].push_back(mesh);
            int mesh_idx = mesh_count++;
            
            // Create node referencing this mesh
            json tri_node;
            tri_node["name"] = name_prefix + "_Triangle_" + std::to_string(obj_index);
            tri_node["mesh"] = mesh_idx;
            
            gltf["nodes"].push_back(tri_node);
            int this_index = node_index++;
            std::cout << "  Triangle " << obj_index << ": vertices=[" << v0.transpose() 
                      << "], [" << v1.transpose() << "], [" << v2.transpose() << "]" << std::endl;
            return this_index;
        }
        
        // Try GroupObject (including TriangleMesh which is a GroupObject)
        auto group_obj = std::dynamic_pointer_cast<GroupObject>(obj);
        if (group_obj && group_obj->size() > 0) {
            // Check if this is a TriangleMesh (group of triangles)
            bool all_triangles = true;
            for (size_t i = 0; i < group_obj->size(); ++i) {
                if (!std::dynamic_pointer_cast<TriangleObject>((*group_obj)[i])) {
                    all_triangles = false;
                    break;
                }
            }
            
            if (all_triangles && group_obj->size() > 0) {
                // Combine into single mesh
                std::cout << "  TriangleMesh " << obj_index << ": combining " << group_obj->size() << " triangles" << std::endl;
                
                json mesh;
                mesh["name"] = name_prefix + "_TriangleMesh_" + std::to_string(obj_index);
                
                // Collect all vertices
                std::vector<Vector3f> all_vertices;
                for (size_t i = 0; i < group_obj->size(); ++i) {
                    auto tri = std::dynamic_pointer_cast<TriangleObject>((*group_obj)[i]);
                    all_vertices.push_back(tri->vertex(0));
                    all_vertices.push_back(tri->vertex(1));
                    all_vertices.push_back(tri->vertex(2));
                }
                
                // Write to buffer
                size_t vertex_offset = binary_data.size();
                for (const auto& v : all_vertices) {
                    binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v.x()), reinterpret_cast<const uint8_t*>(&v.x()) + sizeof(float));
                    binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v.y()), reinterpret_cast<const uint8_t*>(&v.y()) + sizeof(float));
                    binary_data.insert(binary_data.end(), reinterpret_cast<const uint8_t*>(&v.z()), reinterpret_cast<const uint8_t*>(&v.z()) + sizeof(float));
                }
                
                // Buffer view
                json pos_view;
                pos_view["buffer"] = 0;
                pos_view["byteOffset"] = vertex_offset;
                pos_view["byteLength"] = all_vertices.size() * 3 * sizeof(float);
                pos_view["target"] = 34962;
                gltf["bufferViews"].push_back(pos_view);
                int pos_view_idx = buffer_view_count++;
                
                // Accessor
                json pos_accessor;
                pos_accessor["bufferView"] = pos_view_idx;
                pos_accessor["byteOffset"] = 0;
                pos_accessor["componentType"] = 5126;
                pos_accessor["count"] = all_vertices.size();
                pos_accessor["type"] = "VEC3";
                
                // Compute bounds
                Vector3f min_pos = all_vertices[0];
                Vector3f max_pos = all_vertices[0];
                for (const auto& v : all_vertices) {
                    min_pos = min_pos.cwiseMin(v);
                    max_pos = max_pos.cwiseMax(v);
                }
                pos_accessor["min"] = json::array({min_pos.x(), min_pos.y(), min_pos.z()});
                pos_accessor["max"] = json::array({max_pos.x(), max_pos.y(), max_pos.z()});
                gltf["accessors"].push_back(pos_accessor);
                int pos_accessor_idx = accessor_count++;
                
                // Mesh primitive
                json primitive;
                primitive["attributes"]["POSITION"] = pos_accessor_idx;
                primitive["mode"] = 4;
                
                // Use material from first triangle (they should all share same material in TriangleMesh)
                if (group_obj->size() > 0) {
                    auto first_tri = std::dynamic_pointer_cast<TriangleObject>((*group_obj)[0]);
                    if (first_tri && first_tri->material()) {
                        auto it = material_to_index.find(first_tri->material());
                        if (it != material_to_index.end()) {
                            primitive["material"] = it->second;
                        }
                    }
                }
                
                mesh["primitives"] = json::array({primitive});
                gltf["meshes"].push_back(mesh);
                int mesh_idx = mesh_count++;
                
                // Node
                json mesh_node;
                mesh_node["name"] = name_prefix + "_TriangleMesh_" + std::to_string(obj_index);
                mesh_node["mesh"] = mesh_idx;
                
                gltf["nodes"].push_back(mesh_node);
                int this_index = node_index++;
                return this_index;
            } else {
                // General group - create node with children
                json group_node;
                group_node["name"] = name_prefix + "_Group_" + std::to_string(obj_index);
                json children = json::array();
                
                std::cout << "  Group " << obj_index << ": " << group_obj->size() << " children" << std::endl;
                for (size_t i = 0; i < group_obj->size(); ++i) {
                    int child_idx = serializeObject((*group_obj)[i], name_prefix + "_G" + std::to_string(obj_index), i);
                    if (child_idx >= 0) {
                        children.push_back(child_idx);
                    }
                }
                
                if (children.size() > 0) {
                    group_node["children"] = children;
                }
                
                gltf["nodes"].push_back(group_node);
                int this_index = node_index++;
                return this_index;
            }
        }
        
        std::cout << "  Object " << obj_index << ": (unhandled type)" << std::endl;
        return -1;
    };
    
    // Serialize object hierarchy
    std::vector<int> object_node_indices;
    if (group) {
        std::cout << "  Root group has " << group->size() << " objects" << std::endl;
        for (size_t i = 0; i < group->size(); ++i) {
            int node_idx = serializeObject((*group)[i], "Object", i);
            if (node_idx >= 0) {
                object_node_indices.push_back(node_idx);
            }
        }
    }
    
    // Cameras array
    if (camera) {
        gltf["cameras"] = json::array();
        json cam;
        cam["name"] = camera->getType();
        cam["type"] = camera->getType();
        
        if (camera->getType() == "orthographic") {
            auto ortho = std::dynamic_pointer_cast<OrthographicCamera>(camera);
            if (ortho) {
                float size = ortho->getSize();
                cam["orthographic"] = {
                    {"xmag", size},
                    {"ymag", size},
                    {"znear", 0.01f},
                    {"zfar", 1000.0f}
                };
            }
        } else if (camera->getType() == "perspective") {
            auto persp = std::dynamic_pointer_cast<PerspectiveCamera>(camera);
            if (persp) {
                cam["perspective"] = {
                    {"yfov", persp->getFov()},
                    {"znear", 0.01f},
                    {"zfar", 1000.0f}
                };
            }
        }
        
        gltf["cameras"].push_back(cam);
    }
    
    // Scene
    gltf["scenes"] = json::array();
    json scene;
    scene["name"] = "Scene";
    
    // Add background and ambient light extension
    json bg_ext;
    bg_ext["color"] = json::array({background_color.x(), background_color.y(), background_color.z()});
    bg_ext["ambientLight"] = json::array({ambient_light.x(), ambient_light.y(), ambient_light.z()});
    scene["extensions"][EXT_BACKGROUND] = bg_ext;
    extensions_used.insert(EXT_BACKGROUND);
    
    // Scene references all nodes
    scene["nodes"] = json::array();
    if (camera_node_index >= 0) {
        scene["nodes"].push_back(camera_node_index);
    }
    for (int idx : light_node_indices) {
        scene["nodes"].push_back(idx);
    }
    for (int idx : object_node_indices) {
        scene["nodes"].push_back(idx);
    }
    
    gltf["scenes"].push_back(scene);
    gltf["scene"] = 0;  // Default scene
    
    // Add buffer reference if we have binary data
    if (binary_data.size() > 0) {
        // Generate .bin filename
        std::filesystem::path gltf_path(output_path);
        std::filesystem::path bin_path = gltf_path.parent_path() / gltf_path.stem();
        bin_path.replace_extension(".bin");
        
        json buffer;
        buffer["byteLength"] = binary_data.size();
        buffer["uri"] = bin_path.filename().generic_string();
        gltf["buffers"].push_back(buffer);
        
        // Write binary file
        std::cout << "Writing binary data to: " << bin_path.generic_string() << std::endl;
        std::ofstream bin_out(bin_path.generic_string(), std::ios::binary);
        if (!bin_out.is_open()) {
            std::cerr << "Error: Could not open binary output file: " << bin_path.generic_string() << std::endl;
        } else {
            bin_out.write(reinterpret_cast<const char*>(binary_data.data()), binary_data.size());
            bin_out.close();
            std::cout << "  Binary data: " << binary_data.size() << " bytes" << std::endl;
        }
    }
    
    // Extensions used/required
    gltf["extensionsUsed"] = json::array();
    for (const auto& ext : extensions_used) {
        gltf["extensionsUsed"].push_back(ext);
    }
    
    // Only mark KHR_lights_punctual as required if lights are present
    // Don't require custom AALTOGFX extensions so the file can be opened in standard viewers like Blender
    if (num_lights > 0) {
        gltf["extensionsRequired"] = json::array({"KHR_lights_punctual"});
    }
    
    // Write output
    std::cout << "Writing glTF to: " << output_path << std::endl;
    
    std::ofstream out(output_path);
    if (!out.is_open()) {
        std::cerr << "Error: Could not open output file: " << output_path << std::endl;
        return;
    }
    
    out << gltf.dump(2);  // Pretty-print with 2-space indent
    out.close();
    
    std::cout << "glTF serialization complete!" << std::endl;
    std::cout << "  Total nodes: " << node_index << std::endl;
    std::cout << "  Meshes: " << mesh_count << std::endl;
    std::cout << "  Extensions used: " << extensions_used.size() << std::endl;
}

// ====================================================================
// glTF Loading
// ====================================================================

void SceneParser::loadFromGltf(const std::string& gltf_path) {
    std::cout << "Loading glTF from: " << gltf_path << std::endl;
    
    // Read JSON file
    std::ifstream in(gltf_path);
    if (!in.is_open()) {
        std::cerr << "Error: Could not open glTF file: " << gltf_path << std::endl;
        return;
    }
    
    json gltf;
    try {
        in >> gltf;
    } catch (const std::exception& e) {
        std::cerr << "Error parsing glTF JSON: " << e.what() << std::endl;
        return;
    }
    in.close();
    
    std::filesystem::path base_path = std::filesystem::path(gltf_path).parent_path();
    
    // Load binary buffers
    std::vector<std::vector<uint8_t>> buffers;
    if (gltf.contains("buffers")) {
        for (const auto& buffer_def : gltf["buffers"]) {
            if (buffer_def.contains("uri")) {
                std::string uri = buffer_def["uri"];
                std::filesystem::path buffer_path = base_path / uri;
                
                std::ifstream bin_in(buffer_path.generic_string(), std::ios::binary);
                if (!bin_in.is_open()) {
                    std::cerr << "Warning: Could not open buffer file: " << buffer_path.generic_string() << std::endl;
                    buffers.push_back({});
                    continue;
                }
                
                // Read entire buffer
                bin_in.seekg(0, std::ios::end);
                size_t size = bin_in.tellg();
                bin_in.seekg(0, std::ios::beg);
                
                std::vector<uint8_t> buffer_data(size);
                bin_in.read(reinterpret_cast<char*>(buffer_data.data()), size);
                bin_in.close();
                
                buffers.push_back(std::move(buffer_data));
                std::cout << "  Loaded buffer: " << uri << " (" << size << " bytes)" << std::endl;
            }
        }
    }
    
    // Helper: Get data from accessor
    auto getAccessorData = [&](int accessor_idx) -> std::vector<float> {
        std::vector<float> result;
        if (!gltf.contains("accessors") || accessor_idx < 0 || accessor_idx >= gltf["accessors"].size()) {
            return result;
        }
        
        const auto& accessor = gltf["accessors"][accessor_idx];
        int buffer_view_idx = accessor["bufferView"];
        int byte_offset = accessor.value("byteOffset", 0);
        int count = accessor["count"];
        int component_type = accessor["componentType"];
        std::string type = accessor["type"];
        
        // Only support FLOAT (5126) for now
        if (component_type != 5126) {
            std::cerr << "Warning: Unsupported component type: " << component_type << std::endl;
            return result;
        }
        
        // Determine components per element
        int components = 0;
        if (type == "SCALAR") components = 1;
        else if (type == "VEC2") components = 2;
        else if (type == "VEC3") components = 3;
        else if (type == "VEC4") components = 4;
        
        if (components == 0) {
            std::cerr << "Warning: Unsupported accessor type: " << type << std::endl;
            return result;
        }
        
        // Get buffer view
        const auto& buffer_view = gltf["bufferViews"][buffer_view_idx];
        int buffer_idx = buffer_view["buffer"];
        int view_offset = buffer_view["byteOffset"];
        
        // Read floats
        const uint8_t* data_ptr = buffers[buffer_idx].data() + view_offset + byte_offset;
        const float* float_ptr = reinterpret_cast<const float*>(data_ptr);
        
        for (int i = 0; i < count * components; ++i) {
            result.push_back(float_ptr[i]);
        }
        
        return result;
    };
    
    // Load materials
    materials.clear();
    if (gltf.contains("materials")) {
        for (const auto& mat_def : gltf["materials"]) {
            // Check for AALTOGFX_phong_material extension first
            if (mat_def.contains("extensions") && mat_def["extensions"].contains("AALTOGFX_phong_material")) {
                const auto& phong_ext = mat_def["extensions"]["AALTOGFX_phong_material"];
                
                Vector3f diffuse(
                    phong_ext["diffuseColor"][0],
                    phong_ext["diffuseColor"][1],
                    phong_ext["diffuseColor"][2]
                );
                Vector3f specular(
                    phong_ext["specularColor"][0],
                    phong_ext["specularColor"][1],
                    phong_ext["specularColor"][2]
                );
                float exponent = phong_ext["exponent"];
                Vector3f reflective(
                    phong_ext["reflectiveColor"][0],
                    phong_ext["reflectiveColor"][1],
                    phong_ext["reflectiveColor"][2]
                );
                Vector3f transparent(
                    phong_ext["transparentColor"][0],
                    phong_ext["transparentColor"][1],
                    phong_ext["transparentColor"][2]
                );
                float ior = phong_ext["indexOfRefraction"];
                
                auto phong = std::make_shared<PhongMaterial>(
                    diffuse, specular, exponent, reflective, transparent, ior, nullptr
                );
                materials.push_back(phong);
                
                std::cout << "  Material " << materials.size()-1 << ": Phong (diffuse=" 
                          << diffuse.transpose() << ")" << std::endl;
            }
        }
    }
    
    // Load cameras
    if (gltf.contains("cameras") && gltf["cameras"].size() > 0) {
        const auto& cam_def = gltf["cameras"][0];
        std::string type = cam_def["type"];
        
        // Find camera node to get transform
        int camera_node_idx = -1;
        if (gltf.contains("nodes")) {
            for (size_t i = 0; i < gltf["nodes"].size(); ++i) {
                if (gltf["nodes"][i].contains("camera") && gltf["nodes"][i]["camera"] == 0) {
                    camera_node_idx = i;
                    break;
                }
            }
        }
        
        // Extract transform matrix
        Matrix4f cam_matrix = Matrix4f::Identity();
        if (camera_node_idx >= 0 && gltf["nodes"][camera_node_idx].contains("matrix")) {
            const auto& mat_array = gltf["nodes"][camera_node_idx]["matrix"];
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    cam_matrix(row, col) = mat_array[col * 4 + row];
                }
            }
        }
        
        // Decompose matrix to center, direction, up
        Vector3f center = cam_matrix.block<3, 1>(0, 3);
        Vector3f right = cam_matrix.block<3, 1>(0, 0);
        Vector3f up = cam_matrix.block<3, 1>(0, 1);
        Vector3f forward = -cam_matrix.block<3, 1>(0, 2);  // glTF cameras look down -Z
        
        if (type == "orthographic") {
            float size = cam_def["orthographic"]["xmag"];
            camera = std::make_shared<OrthographicCamera>(center, forward, up, size);
            std::cout << "  Camera: Orthographic (size=" << size << ")" << std::endl;
        } else if (type == "perspective") {
            float yfov = cam_def["perspective"]["yfov"];
            camera = std::make_shared<PerspectiveCamera>(center, forward, up, yfov);
            std::cout << "  Camera: Perspective (fov=" << yfov << ")" << std::endl;
        }
    }
    
    // Load lights
    lights.clear();
    num_lights = 0;
    if (gltf.contains("extensions") && gltf["extensions"].contains("KHR_lights_punctual")) {
        const auto& lights_ext = gltf["extensions"]["KHR_lights_punctual"];
        if (lights_ext.contains("lights")) {
            const auto& lights_array = lights_ext["lights"];
            
            // Find light nodes
            for (size_t light_idx = 0; light_idx < lights_array.size(); ++light_idx) {
                const auto& light_def = lights_array[light_idx];
                std::string type = light_def["type"];
                
                // Find node referencing this light
                int light_node_idx = -1;
                if (gltf.contains("nodes")) {
                    for (size_t i = 0; i < gltf["nodes"].size(); ++i) {
                        if (gltf["nodes"][i].contains("extensions") &&
                            gltf["nodes"][i]["extensions"].contains("KHR_lights_punctual") &&
                            gltf["nodes"][i]["extensions"]["KHR_lights_punctual"]["light"] == light_idx) {
                            light_node_idx = i;
                            break;
                        }
                    }
                }
                
                if (type == "directional") {
                    // glTF directional lights emit in -Z direction of local space
                    // Extract direction from node's transformation matrix
                    Vector3f direction(0, 0, -1);  // Default if no matrix
                    
                    if (light_node_idx >= 0 && gltf["nodes"][light_node_idx].contains("matrix")) {
                        // Read the transformation matrix (column-major)
                        const auto& mat_array = gltf["nodes"][light_node_idx]["matrix"];
                        Matrix4f transform;
                        for (int col = 0; col < 4; ++col) {
                            for (int row = 0; row < 4; ++row) {
                                transform(row, col) = mat_array[col * 4 + row];
                            }
                        }
                        
                        // The -Z direction in local space is transformed by the rotation part
                        // Extract the -Z direction: this is the third column of the rotation matrix, negated
                        direction = -transform.block<3, 1>(0, 2);
                        direction.normalize();
                        
                        std::cout << "    Extracted direction from matrix: " << direction.transpose() << std::endl;
                    }
                    
                    Vector3f color(
                        light_def["color"][0],
                        light_def["color"][1],
                        light_def["color"][2]
                    );
                    
                    auto light = std::make_shared<DirectionalLight>(direction, color);
                    lights.push_back(light);
                    num_lights++;
                    std::cout << "  Light " << num_lights-1 << ": Directional (dir=" << direction.transpose() << ")" << std::endl;
                    
                } else if (type == "point") {
                    Vector3f position(0, 0, 0);
                    
                    // Get position from node translation
                    if (light_node_idx >= 0 && gltf["nodes"][light_node_idx].contains("translation")) {
                        const auto& trans = gltf["nodes"][light_node_idx]["translation"];
                        position = Vector3f(trans[0], trans[1], trans[2]);
                    }
                    
                    Vector3f color(
                        light_def["color"][0],
                        light_def["color"][1],
                        light_def["color"][2]
                    );
                    
                    // Get attenuation from extension
                    float constant = 1.0f, linear = 0.0f, quadratic = 0.0f;
                    if (light_def.contains("extensions") && 
                        light_def["extensions"].contains("AALTOGFX_light_attenuation")) {
                        const auto& atten = light_def["extensions"]["AALTOGFX_light_attenuation"];
                        constant = atten["constant"];
                        linear = atten["linear"];
                        quadratic = atten["quadratic"];
                    }
                    
                    auto light = std::make_shared<PointLight>(position, color, constant, linear, quadratic);
                    lights.push_back(light);
                    num_lights++;
                    std::cout << "  Light " << num_lights-1 << ": Point (pos=" << position.transpose() << ")" << std::endl;
                }
            }
        }
    }
    
    // Load background color and ambient light from scene extension
    if (gltf.contains("scenes") && gltf["scenes"].size() > 0) {
        const auto& scene = gltf["scenes"][0];
        if (scene.contains("extensions") && scene["extensions"].contains("AALTOGFX_background")) {
            const auto& bg_ext = scene["extensions"]["AALTOGFX_background"];
            background_color = Vector3f(
                bg_ext["color"][0],
                bg_ext["color"][1],
                bg_ext["color"][2]
            );
            ambient_light = Vector3f(
                bg_ext["ambientLight"][0],
                bg_ext["ambientLight"][1],
                bg_ext["ambientLight"][2]
            );
            std::cout << "  Background: " << background_color.transpose() << std::endl;
            std::cout << "  Ambient: " << ambient_light.transpose() << std::endl;
        }
    }
    
    // Load object hierarchy
    std::function<shared_ptr<ObjectBase>(int)> loadNode;
    loadNode = [&](int node_idx) -> shared_ptr<ObjectBase> {
        if (node_idx < 0 || node_idx >= gltf["nodes"].size()) {
            return nullptr;
        }
        
        const auto& node = gltf["nodes"][node_idx];
        
        // Check for primitive extensions
        if (node.contains("extensions")) {
            const auto& exts = node["extensions"];
            
            // Sphere primitive
            if (exts.contains("AALTOGFX_Sphere_primitive")) {
                const auto& sphere_ext = exts["AALTOGFX_Sphere_primitive"];
                Vector3f center(
                    sphere_ext["center"][0],
                    sphere_ext["center"][1],
                    sphere_ext["center"][2]
                );
                float radius = sphere_ext["radius"];
                
                shared_ptr<Material> mat = nullptr;
                if (sphere_ext.contains("material")) {
                    int mat_idx = sphere_ext["material"];
                    if (mat_idx >= 0 && mat_idx < materials.size()) {
                        mat = materials[mat_idx];
                    }
                }
                
                return std::make_shared<SphereObject>(center, radius, mat);
            }
            
            // Plane primitive
            if (exts.contains("AALTOGFX_Plane_primitive")) {
                const auto& plane_ext = exts["AALTOGFX_Plane_primitive"];
                Vector3f normal(
                    plane_ext["normal"][0],
                    plane_ext["normal"][1],
                    plane_ext["normal"][2]
                );
                float offset = plane_ext["offset"];
                
                shared_ptr<Material> mat = nullptr;
                if (plane_ext.contains("material")) {
                    int mat_idx = plane_ext["material"];
                    if (mat_idx >= 0 && mat_idx < materials.size()) {
                        mat = materials[mat_idx];
                    }
                }
                
                return std::make_shared<PlaneObject>(normal, offset, mat);
            }
        }
        
        // Check for mesh
        if (node.contains("mesh")) {
            int mesh_idx = node["mesh"];
            const auto& mesh_def = gltf["meshes"][mesh_idx];
            
            // Load all primitives in this mesh
            auto group = std::make_shared<GroupObject>();
            
            for (const auto& primitive : mesh_def["primitives"]) {
                if (!primitive.contains("attributes") || !primitive["attributes"].contains("POSITION")) {
                    continue;
                }
                
                int pos_accessor_idx = primitive["attributes"]["POSITION"];
                std::vector<float> positions = getAccessorData(pos_accessor_idx);
                
                // Get material
                shared_ptr<Material> mat = nullptr;
                if (primitive.contains("material")) {
                    int mat_idx = primitive["material"];
                    if (mat_idx >= 0 && mat_idx < materials.size()) {
                        mat = materials[mat_idx];
                    }
                }
                
                // Create triangles (assuming positions are laid out as triangles)
                for (size_t i = 0; i + 8 < positions.size(); i += 9) {
                    Vector3f v0(positions[i], positions[i+1], positions[i+2]);
                    Vector3f v1(positions[i+3], positions[i+4], positions[i+5]);
                    Vector3f v2(positions[i+6], positions[i+7], positions[i+8]);
                    
                    auto tri = std::make_shared<TriangleObject>(v0, v1, v2, mat);
                    group->insert(tri);
                }
            }
            
            // If single triangle, return it directly; otherwise return group
            if (group->size() == 1) {
                return (*group)[0];
            }
            return group;
        }
        
        // Check for transform
        if (node.contains("matrix")) {
            const auto& mat_array = node["matrix"];
            Matrix4f matrix;
            for (int col = 0; col < 4; ++col) {
                for (int row = 0; row < 4; ++row) {
                    matrix(row, col) = mat_array[col * 4 + row];
                }
            }
            
            // Load child
            shared_ptr<ObjectBase> child = nullptr;
            if (node.contains("children") && node["children"].size() > 0) {
                child = loadNode(node["children"][0]);
            }
            
            if (child) {
                return std::make_shared<TransformObject>(matrix, child);
            }
        }
        
        // Check for group (node with multiple children)
        if (node.contains("children") && node["children"].size() > 0) {
            auto group_obj = std::make_shared<GroupObject>();
            for (const auto& child_idx : node["children"]) {
                auto child = loadNode(child_idx);
                if (child) {
                    group_obj->insert(child);
                }
            }
            if (group_obj->size() > 0) {
                return group_obj;
            }
        }
        
        return nullptr;
    };
    
    // Load scene nodes
    group = std::make_shared<GroupObject>();
    if (gltf.contains("scenes") && gltf["scenes"].size() > 0) {
        const auto& scene = gltf["scenes"][0];
        std::cout << "  Loading scene nodes..." << std::endl;
        if (scene.contains("nodes")) {
            std::cout << "  Scene has " << scene["nodes"].size() << " nodes" << std::endl;
            for (const auto& node_idx : scene["nodes"]) {
                int idx = node_idx;
                std::cout << "    Processing node " << idx << std::endl;
                
                // Skip camera and light nodes
                if (gltf["nodes"][idx].contains("camera")) {
                    std::cout << "      Skipping camera node" << std::endl;
                    continue;
                }
                if (gltf["nodes"][idx].contains("extensions") &&
                    gltf["nodes"][idx]["extensions"].contains("KHR_lights_punctual")) {
                    std::cout << "      Skipping light node" << std::endl;
                    continue;
                }
                
                auto obj = loadNode(idx);
                if (obj) {
                    std::cout << "      Loaded object successfully" << std::endl;
                    group->insert(obj);
                } else {
                    std::cout << "      Failed to load object" << std::endl;
                }
            }
        }
    }
    
    std::cout << "glTF loading complete!" << std::endl;
    std::cout << "  Loaded " << materials.size() << " materials" << std::endl;
    std::cout << "  Loaded " << num_lights << " lights" << std::endl;
    std::cout << "  Loaded " << group->size() << " root objects" << std::endl;
}
