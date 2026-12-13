    {
        float spacing;
        float thickness;
        float2 canvasSize;   // grid quad size in canvas pixels
        float4 gridColor;
        float4 gridOrigin;   // xy = grid quad top-left in canvas coordinates
    };

    struct PSInput
    {
        float4 pos   : SV_POSITION;
        float2 uv    : TEXCOORD0;    // unit quad UV forwarded from VS
    };

    float4 main(PSInput input) : SV_TARGET
    {
        // Reconstruct the absolute canvas position so grid lines stay locked
        // to the composition origin (0,0) regardless of the quad's placement.
        float2 canvas_pos = gridOrigin.xy + input.uv * canvasSize;
        // Symmetric distance to the nearest grid line, correct for negative
        // canvas coordinates (viewport extends into the pasteboard).
        float2 grid = abs(fmod(canvas_pos, spacing));
        grid = min(grid, spacing - grid);
        if (grid.x < thickness || grid.y < thickness)
            return gridColor;
        discard;
        return float4(0.0, 0.0, 0.0, 0.0);
    }
