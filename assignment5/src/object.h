#pragma once

#include <memory>
#include <vector>
#include <string>

#include "material.h"
//#include "base/Math.h"
//#include "3d/Mesh.h"

using std::vector, std::string;

struct Ray;
struct Hit;
class Material;

// This is the base class for the all the kinds of objects in the scene.
// Its subclasses are Groups, Transforms, Triangles, Planes, Spheres, etc.
// The base class defines functions for intersecting rays with the contents.
class ObjectBase
{
public:
	ObjectBase() : material_(nullptr) {}
	ObjectBase(shared_ptr<Material> m) : material_(m) {}
	//Object3D(Material* m, FW::Mesh<FW::VertexPNT>* mesh) : material_(m), preview_mesh(mesh) { set_preview_materials(); }
	virtual ~ObjectBase() { }

	// Intersect ray with the object.
	// You need to fill in the implementations for several types of objects.
	// Hit is the structure that maintains information about the closest hit found
	// so far. Tmin defines the starting point for the ray, which you can use
	// for dealing with those pesky epsilon issues.
	virtual bool intersect(const Ray& r, Hit& h, float tmin) const = 0;

    virtual void preview_render(const Matrix4f& objectToWorld) const = 0;

	shared_ptr<Material> material() const { return material_; }
	void set_material(shared_ptr<Material> m) { material_ = m; }

    //virtual nlohmann::json to_json_impl() const = 0;
    //virtual void from_json_impl(const nlohmann::json& j) = 0;
    //virtual string class_name() const = 0
    //nlohmann::json to_json();
    //shared_ptr<ObjectBase> from_json(const nlohmann::json& j);

	//void set_preview_materials() {
	//	if (preview_mesh == nullptr) return;
	//	for (int i = 0; i < preview_mesh->numSubmeshes(); i++) {
	//		auto& mat = preview_mesh->material(i);
	//		mat.diffuse = Vector4f(material_->diffuse_color(Vector3f(.0f)), 1.0f);
	//		mat.specular = material_->reflective_color(Vector3f(.0f));
	//		mat.glossiness = 200.0f;
	//	}
	//}

protected:
	shared_ptr<Material> material_;
};

class BoxObject : public ObjectBase
{
public:
	BoxObject(const Vector3f& min, const Vector3f& max, shared_ptr<Material> m) :
		ObjectBase(m), m_min(min), m_max(max) {

		//preview_mesh.reset((FW::Mesh<FW::VertexPNT>*)FW::importMesh("preview_assets/cube.obj"));
		//set_preview_materials();
	}
	bool intersect(const Ray& r, Hit& h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

    //virtual string class_name() const override { return "box"; }
    //virtual nlohmann::json to_json_impl() const override
    //{
    //    return nlohmann::json{
    //        {"m_min", m_min},
    //        {"m_max", m_max}
    //    };
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //    m_min = j.at("m_min").get<Vector3f>();
    //    m_max = j.at("m_max").get<Vector3f>();
    //}

private:
	Vector3f	m_min;
	Vector3f	m_max;
};

class GroupObject : public ObjectBase
{
public:
	GroupObject() {}
	GroupObject(shared_ptr<Material> m) : ObjectBase(m) {}

	bool intersect(const Ray& r, Hit& h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

	size_t size() const { return objects_.size(); }
	shared_ptr<ObjectBase> operator[](int i) const;
	void insert(shared_ptr<ObjectBase> o);

    //virtual string class_name() const override { return "group"; }
    //virtual nlohmann::json to_json_impl() const override
    //{
    //    nlohmann::json payload = nlohmann::json::array();
    //    for (const auto& o : objects_)
    //        payload.push_back(o->to_json());
    //    return payload;
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //}

private:
	vector<shared_ptr<ObjectBase>> objects_;
};

class PlaneObject : public ObjectBase
{
public:
	PlaneObject(const Vector3f& normal, float offset, shared_ptr<Material> m) :
		ObjectBase(m), normal_(normal.normalized()), offset_(offset) {
		//preview_mesh.reset((FW::Mesh<FW::VertexPNT>*)FW::importMesh("preview_assets/plane.obj"));
		//set_preview_materials();
	}

	bool intersect(const Ray& r, Hit& h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

	const Vector3f& normal() const { return normal_; }
	float offset() const { return offset_; }

    //virtual nlohmann::json to_json_impl() const override
    //{
    //    return nlohmann::json {
    //        {"normal", normal_},
    //        {"offset", offset_}
    //    };
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //    normal_ = j.at("normal").get<Vector3f>();
    //    offset_ = j.at("offset").get<float>();
    //}
    //virtual string class_name() const override { return "plane"; }


private:
	Vector3f normal_;
	float offset_;
};

class SphereObject : public ObjectBase
{
public:
	SphereObject(const Vector3f& center, float radius, shared_ptr<Material> m) :
		ObjectBase(m), center_(center), radius_(radius) {
		//preview_mesh.reset((FW::Mesh<FW::VertexPNT>*)FW::importMesh("preview_assets/sphere.obj"));
		//set_preview_materials();
	}

	bool intersect(const Ray& r, Hit& h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

	const Vector3f& center() const { return center_; }
	float radius() const { return radius_; }

    //virtual nlohmann::json to_json_impl() const override
    //{
    //    return nlohmann::json{
    //        {"center", center_},
    //        {"radius", radius_}
    //    };
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //    center_ = j.at("center").get<Vector3f>();
    //    radius_ = j.at("radius").get<float>();
    //}
    //virtual string class_name() const override { return "sphere"; }


private:
	Vector3f center_;
	float radius_;
};

// A Transform wraps an object. When intersecting it with
// a ray, you need to transform the ray into the coordinate
// system "inside" the transform as described in the lecture.
class TransformObject : public ObjectBase
{
public:
	TransformObject(const Matrix4f& m, shared_ptr<ObjectBase> o);

	bool intersect(const Ray &r, Hit &h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

	const Matrix4f& matrix() const { return matrix_; }
	const shared_ptr<ObjectBase>& object() const { return object_; }

    //virtual nlohmann::json to_json_impl() const override
    //{
    //    return nlohmann::json{
    //        {"matrix", matrix_},
    //        {"object", object_->to_json()},
    //    };
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //    matrix_ = j.at("matrix").get<Matrix4f>();
    //    object_ = from_json(j.at("object"));
    //}
    //virtual string class_name() const override { return "transform"; }


private:
	Matrix4f                matrix_;
	Matrix4f                inverse_;
	Matrix4f                inverse_transpose_;
	shared_ptr<ObjectBase>  object_;
};

class TriangleObject : public ObjectBase
{
public:
	// a triangle contains, in addition to the vertices, 2D texture coordinates,
	// often called "uv coordinates".
	TriangleObject(const Vector3f& a, const Vector3f& b, const Vector3f &c, shared_ptr<Material> m);

	bool intersect(const Ray &r, Hit &h, float tmin) const override;
	void preview_render(const Matrix4f& objectToWorld) const override;

	const Vector3f& vertex(int i) const;

    //virtual nlohmann::json to_json_impl() const override
    //{
    //    return nlohmann::json{
    //        {"v0", vertices_[0]},
    //        {"v1", vertices_[1]},
    //        {"v2", vertices_[2]}
    //    };
    //}
    //virtual void from_json_impl(const nlohmann::json& j) override
    //{
    //    vertices_[0] = j.at("v0").get<Vector3f>();
    //    vertices_[1] = j.at("v1").get<Vector3f>();
    //    vertices_[2] = j.at("v2").get<Vector3f>();
    //}
    //virtual string class_name() const override { return "triangle"; }


private:
	Vector3f vertices_[3];
};
