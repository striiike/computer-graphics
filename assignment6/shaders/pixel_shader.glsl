#version 330

// Control flags
uniform bool setDiffuseToZero;
uniform bool setSpecularToZero;

// 0: full PBR shader, 1: base color, 2: metallic, 3: roughness
// 4: GGX distribution D, 5: GGX geometry G, 6: Fresnel F
// 7: normal map texture, 8: final normal
uniform int renderMode;

// Material parameters (GLTF PBR)
uniform vec4 baseColorFactor;
uniform float metallicFactor;
uniform float roughnessFactor;
uniform float normalScale;
uniform vec3 emissiveFactor;

// Texture presence flags
uniform bool hasBaseColorTexture;
uniform bool hasMetallicRoughnessTexture;
uniform bool hasNormalTexture;
uniform bool hasOcclusionTexture;
uniform bool hasEmissiveTexture;

// Texture samplers
uniform sampler2D baseColorSampler;          // RGBA, sRGB
uniform sampler2D metallicRoughnessSampler;  // B=metallic, G=roughness, linear
uniform sampler2D normalSampler;             // Tangent-space normal, linear
uniform sampler2D occlusionSampler;          // R=occlusion, linear
uniform sampler2D emissiveSampler;           // RGB, sRGB

// Lighting information
uniform int  numLights;
uniform vec3 lightIntensities[8];
uniform vec3 lightDirections[8];
uniform vec3 lightDirectionsWorld[8];
uniform bool useWorldSpaceLighting;
uniform vec3 cameraPositionWorld;

// Interpolated inputs from vertex shader
in vec3     positionVarying;
in vec3     positionWorldVarying;
in vec3     normalVarying;       // Camera-space normal
in vec3     normalWorldVarying;
in vec3     tangentVarying;      // Camera-space tangent
in vec3     tangentWorldVarying;
in vec3     bitangentVarying;    // Camera-space bitangent
in vec3     bitangentWorldVarying;
in vec2     texCoordVarying;
in vec2     shadowUV[3];         // Shadow map UVs (one per light, up to 3)
in float    lightDist[3];        // Shadow map depths (one per light, up to 3)

// Output color
out vec4 outColor;

// Shadow mapping
uniform sampler2D shadowSampler[3];
uniform bool shadowMaps;
uniform float shadowEps;

// Tone mapping
uniform float exposure;
uniform bool useToneMapping;

const float PI = 3.14159265359;

// Khronos PBR Neutral Tone Mapper (optional extra credit)
// https://github.com/KhronosGroup/ToneMapping/tree/main/PBR_Neutral
vec3 PBRNeutralToneMapping(vec3 color)
{
    const float A = 0.15;
    const float B = 0.50;
    const float C = 0.10;
    const float D = 0.20;
    const float E = 0.02;
    const float F = 0.30;
    const float W = 11.2;

    color = max(color, vec3(0.0));
    vec3 numerator = color * (A * color + vec3(C * B)) + vec3(D * E);
    vec3 denominator = color * (A * color + vec3(B)) + vec3(D * F);
    vec3 mapped = numerator / denominator - vec3(E / F);

    vec3 whiteNumerator = vec3(W * (A * W + C * B) + D * E);
    vec3 whiteDenominator = vec3(W * (A * W + B) + D * F);
    vec3 whiteMapped = whiteNumerator / whiteDenominator - vec3(E / F);

    return mapped / whiteMapped;
}

// =============================================================================
// Implement these functions according to the handout.
// =============================================================================

// GGX Distribution function D - see R2
float D_GGX(float NdotH, float alphaRoughness)
{
    // YOUR CODE HERE (R2)
    float Nh = max(NdotH, 0.0);
    float a2 = alphaRoughness * alphaRoughness;
    float base = Nh * Nh * (a2 - 1.0) + 1.0;
    float denom = max(base, 0.0001);
    float denomFull = PI * denom * denom;
    return a2 / max(0.0001, denomFull);
}

// Smith geometry term G1 - see R3
float G1_GGX(float NdotX, float alphaRoughness)
{
    // YOUR CODE HERE (R3)
    float Nx = max(NdotX, 0.0);
    float a2 = alphaRoughness * alphaRoughness;
    float denom = Nx + sqrt(a2 + (1.0 - a2) * Nx * Nx);
    return (2.0 * Nx) / max(denom, 1e-4);
}

// Combined Smith geometry term - see R3
float G_Smith(float NdotV, float NdotL, float alphaRoughness)
{
    return G1_GGX(NdotV, alphaRoughness) * G1_GGX(NdotL, alphaRoughness);
}

// Fresnel-Schlick approximation - see R4
vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    float m = clamp(1.0 - cosTheta, 0.0, 1.0);
    float factor = pow(m, 5.0);
    return F0 + (1.0 - F0) * factor;
}

void main()
{
    // === 1. TEXTURE SAMPLING (R1) ===
    
    // Sample base color texture
    vec4 baseColor = baseColorFactor;
    if (hasBaseColorTexture)
    {
        // YOUR CODE HERE (R1)
        baseColor *= texture(baseColorSampler, texCoordVarying);
    }

    // Sample metallic and roughness from combined texture
    float metallic = metallicFactor;
    float roughness = roughnessFactor;
    if (hasMetallicRoughnessTexture)
    {
        vec4 mr = texture(metallicRoughnessSampler, texCoordVarying);
        // YOUR CODE HERE (R1)
        metallic *= mr.b;
        roughness *= mr.g;
    }
    
    // Clamp roughness to prevent numerical issues
    roughness = max(roughness, 0.04);

    // Debug: Show base color only (R1)
    if (renderMode == 1)
    {
        outColor = vec4(baseColor.rgb, 1);
        return;
    }
    
    // Debug: Show metallic channel (R1)
    if (renderMode == 2)
    {
        outColor = vec4(vec3(metallic), 1);
        return;
    }
    
    // Debug: Show roughness channel (R1)
    if (renderMode == 3)
    {
        outColor = vec4(vec3(roughness), 1);
        return;
    }

    // === 2. NORMAL MAPPING (Extra Credit) ===
        vec3 N_camera = normalize(normalVarying);
        vec3 T_camera = normalize(tangentVarying);
        vec3 B_camera = normalize(bitangentVarying);
        vec3 N_world = normalize(normalWorldVarying);
        vec3 T_world = normalize(tangentWorldVarying);
        vec3 B_world = normalize(bitangentWorldVarying);
        vec3 N = useWorldSpaceLighting ? N_world : N_camera;
        vec3 T = useWorldSpaceLighting ? T_world : T_camera;
        vec3 B = useWorldSpaceLighting ? B_world : B_camera;
        vec3 positionWorld = positionWorldVarying;
    
        if (hasNormalTexture)
        {
            // Sample and unpack tangent-space normal
            vec3 normalTS = texture(normalSampler, texCoordVarying).xyz * 2.0 - 1.0;
            normalTS.xy *= normalScale;
            mat3 TBN = mat3(T, B, N);
            N = normalize(TBN * normalTS);

            // Debug: Show normal map texture (raw values)
            if (renderMode == 7)
            {
                outColor = vec4(texture(normalSampler, texCoordVarying).xyz, 1);
                return;
            }
        }
    
        // Debug: Show final normal matching the currently selected space
        if (renderMode == 8)
        {
            outColor = vec4(N * 0.5 + 0.5, 1);
            return;
        }

    // === 3. PBR MATERIAL SETUP ===
    
    // YOUR CODE HERE (R4): Compute F0 (base reflectance)
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic);
    
    float alphaRoughness = roughness * roughness;
    vec3 V = useWorldSpaceLighting ? normalize(cameraPositionWorld - positionWorld) : normalize(-positionVarying);
    float NdotV = max(dot(N, V), 0.001);

    // === 4. LIGHTING LOOP ===
    vec3 Lo = vec3(0.0);
    
    for (int i = 0; i < numLights; ++i)
    {
        vec3 Li = lightIntensities[i];
        vec3 direction = useWorldSpaceLighting ? lightDirectionsWorld[i] : lightDirections[i];
        vec3 L = normalize(direction);
        
        // Skip inactive lights
        if (max(max(Li.r, Li.g), Li.b) == 0.0)
            continue;
        
        float NdotL = max(dot(N, L), 0.001);
        
        // Compute half vector
        vec3 H = normalize(V + L);
        float NdotH = max(dot(N, H), 0.0);
        float VdotH = max(dot(V, H), 0.0);
        
        // Evaluate BRDF terms (R2, R3, R4)
        vec3 F = fresnelSchlick(VdotH, F0);
        float D = D_GGX(NdotH, alphaRoughness);
        float G = G_Smith(NdotV, NdotL, alphaRoughness);
        
        // YOUR CODE HERE (R5): Compute specular and diffuse BRDFs
        vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-4);
        vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
        vec3 diffuse = kD * baseColor.rgb / PI;
        
        if (setDiffuseToZero)
            diffuse = vec3(0.0);
        if (setSpecularToZero)
            specular = vec3(0.0);
        
        // Shadow mapping
        if (shadowMaps)
        {
            float shadow = float(texture(shadowSampler[i], shadowUV[i]).x + shadowEps >= lightDist[i]);
            Li *= shadow;
        }
        
        // Debug modes
        if (renderMode == 4)  // D term only
        {
            Lo += vec3(D) * Li * NdotL;
        }
        else if (renderMode == 5)  // G term only
        {
            Lo += vec3(G * 0.1) * Li * NdotL;
        }
        else if (renderMode == 6)  // F term only
        {
            Lo += F * Li * NdotL;
        }
        else  // Full PBR (renderMode == 0)
        {
            Lo += (diffuse + specular) * Li * NdotL;
        }
    }
    
    // Sample occlusion texture (affects ambient lighting only per glTF spec)
    float occlusion = 1.0;
    if (hasOcclusionTexture)
    {
        occlusion = texture(occlusionSampler, texCoordVarying).r;
    }
    
    // only apply emission, ambient if we're running the full PBR shader
    if (renderMode == 0)
    {
        // Add ambient lighting (minimal fill light for areas not directly lit)
        // Occlusion affects ambient lighting
        vec3 ambient = vec3(0.03) * baseColor.rgb * (1.0 - metallic) * occlusion;
        Lo += ambient;
        
        // Add emissive contribution (not affected by lighting or occlusion)
        vec3 emissive = emissiveFactor;
        if (hasEmissiveTexture)
        {
            emissive *= texture(emissiveSampler, texCoordVarying).rgb;
        }
        Lo += emissive;
    }
    
    // Apply exposure
    Lo *= exposure;
    
    // Apply tone mapping (optional, extra credit)
    if (useToneMapping)
        Lo = PBRNeutralToneMapping(Lo);
    
    // Apply gamma correction for sRGB display
    Lo = pow(Lo, vec3(1.0/2.2));
    
    outColor = vec4(Lo, 1.0);
}
