#pragma once

#include "args.h"

class Filter
{
public:

    Filter();
    virtual ~Filter();

    virtual float getSupportRadius() const = 0;

	// assuming the filter is centered at the origin, what is the weight at (x,y)?
    virtual float getWeight( const Vector2f& p ) const = 0;

	// call this to instantiate the proper subclass
    static Filter* constructFilter(const string& t, float radius);

    // The names of all implemented filters. Defined in filter.cpp.
    // If you add something, remember to update this!
    static const std::array<const char*, 3> filter_names;
};

class BoxFilter : public Filter
{
public:
    // CONSTRUCTOR & DESTRUCTOR
    BoxFilter( float _radius );
	virtual ~BoxFilter() {}

    float getSupportRadius() const override;
    float getWeight( const Vector2f& p ) const override;

private:
    float radius;
};

class TentFilter : public Filter
{
public:

    TentFilter( float _radius );
	virtual ~TentFilter() {}

    float getSupportRadius() const override;
    float getWeight( const Vector2f& p ) const override;

private:
    float radius;
};

class GaussianFilter : public Filter
{
public:

    GaussianFilter( float _sigma );
	virtual ~GaussianFilter() {}

    float getSupportRadius() const override;
    float getWeight( const Vector2f& p ) const override;

private: 
    float sigma;
    float radius;
};

