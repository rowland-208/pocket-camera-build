FeatureScript 3132;
import(path : "onshape/std/common.fs", version : "3132.0");

function block(context is Context, id is Id, a is Vector, b is Vector) returns Query
{
    fCuboid(context, id, { "corner1" : a * millimeter, "corner2" : b * millimeter });
    return qCreatedBy(id, EntityType.BODY);
}

function cylinder(context is Context, id is Id, a is Vector, b is Vector, radius is number) returns Query
{
    fCylinder(context, id, { "bottomCenter" : a * millimeter, "topCenter" : b * millimeter,
                "radius" : radius * millimeter });
    return qCreatedBy(id, EntityType.BODY);
}

function subtract(context is Context, id is Id, target is Query, tools is array)
{
    opBoolean(context, id, { "targets" : target, "tools" : qUnion(tools),
                "operationType" : BooleanOperationType.SUBTRACTION });
}

function namePart(context is Context, part is Query, name is string)
{
    setProperty(context, { "entities" : part, "propertyType" : PropertyType.NAME, "value" : name });
}

const WIDTH = { (millimeter) : [72, 85, 130] } as LengthBoundSpec;
const HEIGHT = { (millimeter) : [46, 52, 85] } as LengthBoundSpec;
const DEPTH = { (millimeter) : [22, 25, 40] } as LengthBoundSpec;
const PANEL = { (millimeter) : [1.5, 3.175, 5] } as LengthBoundSpec;
const LENS = { (millimeter) : [5, 7, 11] } as LengthBoundSpec;
const PORT_WIDTH = { (millimeter) : [7, 9.5, 13.5] } as LengthBoundSpec;
const PORT_HEIGHT = { (millimeter) : [3, 3.8, 7.2] } as LengthBoundSpec;
const PORT_OFFSET = { (millimeter) : [-20, 0, 20] } as LengthBoundSpec;
const PORT_DEPTH = { (millimeter) : [4, 13, 32] } as LengthBoundSpec;
const FINDER_WIDTH = { (millimeter) : [12, 19, 24] } as LengthBoundSpec;
const FINDER_HEIGHT = { (millimeter) : [6, 8, 10] } as LengthBoundSpec;

annotation { "Feature Type Name" : "KeychainCameraEnclosure",
             "Feature Type Description" : "Flat camera faces, printed chassis with integrated finder, and lens bezel." }
export const keychainCameraEnclosure = defineFeature(function(context is Context, id is Id, definition is map)
    precondition
    {
        annotation { "Name" : "Body width" }
        isLength(definition.width, WIDTH);
        annotation { "Name" : "Body height" }
        isLength(definition.height, HEIGHT);
        annotation { "Name" : "Body depth" }
        isLength(definition.depth, DEPTH);
        annotation { "Name" : "Face stock thickness" }
        isLength(definition.panel, PANEL);
        annotation { "Name" : "Lens opening diameter" }
        isLength(definition.lens, LENS);
        annotation { "Name" : "USB cutout width along side wall" }
        isLength(definition.portWidth, PORT_WIDTH);
        annotation { "Name" : "USB cutout height across body depth" }
        isLength(definition.portHeight, PORT_HEIGHT);
        annotation { "Name" : "USB offset upward from lens center" }
        isLength(definition.portOffset, PORT_OFFSET);
        annotation { "Name" : "USB center depth from front" }
        isLength(definition.portDepth, PORT_DEPTH);
        annotation { "Name" : "Finder clear width" }
        isLength(definition.finderWidth, FINDER_WIDTH);
        annotation { "Name" : "Finder clear height" }
        isLength(definition.finderHeight, FINDER_HEIGHT);
    }
    {
        const w = definition.width / millimeter;
        const h = definition.height / millimeter;
        const d = definition.depth / millimeter;
        const p = definition.panel / millimeter;
        const lensRadius = definition.lens / millimeter / 2;
        const usbHalfWidth = definition.portWidth / millimeter / 2;
        const usbHalfHeight = definition.portHeight / millimeter / 2;
        const usbEndOffset = usbHalfWidth - usbHalfHeight;
        if (usbEndOffset <= 0)
            throw regenError("The USB slot width must exceed its height.", ["portWidth", "portHeight"]);
        const usbY = h * 0.44 + definition.portOffset / millimeter;
        const usbZ = definition.portDepth / millimeter;
        const fw = definition.finderWidth / millimeter / 2;
        const fh = definition.finderHeight / millimeter / 2;
        if (d - 2 * p < 16)
            throw regenError("Leave at least 16 mm between the two faces for the camera stack.", ["depth", "panel"]);
        // Panel-mount flange sits against the inside of the left wall.
        const flangeHalfWidth = 25.2 / 2;
        const flangeHalfHeight = 8.2 / 2;
        const mountHalfPitch = 17 / 2;
        const mountHoleRadius = 2.5 / 2;
        if (usbZ - flangeHalfHeight < p + 0.25 || usbZ + flangeHalfHeight > d - p - 0.25)
            throw regenError("Leave room for the USB mount flange between the face panels.", ["portDepth"]);
        const finderCornerBottom = h - 10 - fh - 1;
        if (usbY - flangeHalfWidth < 9.25 || usbY + flangeHalfWidth > finderCornerBottom - 0.25)
            throw regenError("Keep the USB mount flange between the lower screw support and the finder corner.", ["portOffset"]);

        // Looking at the front: X goes right, Y goes up, Z goes into the camera.
        const wall = 2.5;
        const rearZ = d - p;
        const lensX = w / 2;
        const lensY = h * 0.44;
        const fx = 20;
        const fy = h - 10;
        const front = block(context, id + "front", vector(0, 0, 0), vector(w, h, p));
        const rear = block(context, id + "rear", vector(0, 0, rearZ), vector(w, h, d));
        const chassis = block(context, id + "chassis", vector(0, 0, p), vector(w, h, rearZ));

        const voids = [
            block(context, id + "cavityVertical", vector(9, wall, p - 1), vector(w - 9, h - wall, rearZ + 1)),
            block(context, id + "cavityHorizontal", vector(wall, 9, p - 1), vector(w - wall, h - 9, rearZ + 1)),
            block(context, id + "usb", vector(-1, usbY - usbEndOffset, usbZ - usbHalfHeight),
                  vector(wall + 1, usbY + usbEndOffset, usbZ + usbHalfHeight)),
            cylinder(context, id + "usbLowerEnd",
                     vector(-1, usbY - usbEndOffset, usbZ),
                     vector(wall + 1, usbY - usbEndOffset, usbZ), usbHalfHeight),
            cylinder(context, id + "usbUpperEnd",
                     vector(-1, usbY + usbEndOffset, usbZ),
                     vector(wall + 1, usbY + usbEndOffset, usbZ), usbHalfHeight),
            cylinder(context, id + "usbMountLower",
                     vector(-1, usbY - mountHalfPitch, usbZ),
                     vector(wall + 1, usbY - mountHalfPitch, usbZ), mountHoleRadius),
            cylinder(context, id + "usbMountUpper",
                     vector(-1, usbY + mountHalfPitch, usbZ),
                     vector(wall + 1, usbY + mountHalfPitch, usbZ), mountHoleRadius)
        ];
        subtract(context, id + "hollow", chassis, voids);

        const finderCorner = block(context, id + "finderCorner",
                vector(wall - 0.5, finderCornerBottom, p),
                vector(fx + fw + 1, h - wall + 0.5, rearZ));
        const buttonX = w - 19;
        const buttonZ = d / 2;
        const buttonRoof = 1.1; // Leaves 0.4 mm above the case at full travel.
        const buttonBaseDepth = 3.9;
        const buttonBaseHalf = (12 + 0.5) / 2;
        const buttonShaftRadius = 6.75 / 2;
        const buttonPocketTop = h - buttonRoof;
        const buttonMountBottom = buttonPocketTop - buttonBaseDepth - 0.3;
        const mountHalf = buttonBaseHalf + 1.25;
        const buttonMount = block(context, id + "buttonMount",
                vector(buttonX - mountHalf, buttonMountBottom, buttonZ - mountHalf),
                vector(buttonX + mountHalf, h - 0.5, buttonZ + mountHalf));

        const joinId = id + "integrateMounts";
        const chassisBodies = qUnion([chassis, finderCorner, buttonMount]);
        opBoolean(context, joinId, { "tools" : chassisBodies, "operationType" : BooleanOperationType.UNION });
        const integratedChassis = qUnion([chassisBodies, qCreatedBy(joinId, EntityType.BODY)]);
        subtract(context, id + "cutButton", integratedChassis, [
            block(context, id + "buttonBasePocket",
                vector(buttonX - buttonBaseHalf, buttonMountBottom - 1, buttonZ - buttonBaseHalf),
                vector(buttonX + buttonBaseHalf, buttonPocketTop, buttonZ + buttonBaseHalf)),
            cylinder(context, id + "buttonShaftOpening",
                vector(buttonX, buttonPocketTop - 0.5, buttonZ),
                vector(buttonX, h + 1, buttonZ), buttonShaftRadius)
        ]);
        subtract(context, id + "openTunnel", integratedChassis, [
            block(context, id + "tunnelBore", vector(fx - fw, fy - fh, p - 1), vector(fx + fw, fy + fh, rearZ + 1))]);

        const holes = [[5.5, 5.5], [w - 5.5, 5.5], [5.5, h - 5.5], [w - 5.5, h - 5.5]];
        for (var i = 0; i < size(holes); i += 1)
        {
            const x = holes[i][0];
            const y = holes[i][1];
            subtract(context, id + ("cutFront" ~ i), front, [
                cylinder(context, id + ("frontHole" ~ i), vector(x, y, -1), vector(x, y, p + 1), 1.1)]);
            subtract(context, id + ("cutRear" ~ i), rear, [
                cylinder(context, id + ("rearHole" ~ i), vector(x, y, rearZ - 1), vector(x, y, d + 1), 1.1)]);
            subtract(context, id + ("cutChassisHole" ~ i), integratedChassis, [
                cylinder(context, id + ("chassisHole" ~ i), vector(x, y, p - 1), vector(x, y, rearZ + 1), 1.1)]);
        }

        subtract(context, id + "cutFrontOpenings", front, [
            cylinder(context, id + "lensBore", vector(lensX, lensY, -1), vector(lensX, lensY, p + 1), lensRadius),
            block(context, id + "frontSight", vector(fx - fw, fy - fh, -1), vector(fx + fw, fy + fh, p + 1))]);
        subtract(context, id + "cutRearOpening", rear, [
            block(context, id + "rearSight", vector(fx - fw, fy - fh, rearZ - 1), vector(fx + fw, fy + fh, d + 1))]);

        const bezel = cylinder(context, id + "bezel", vector(lensX, lensY, -1.2),
                         vector(lensX, lensY, 0), 7);
        subtract(context, id + "openBezel", bezel, [
            cylinder(context, id + "bezelBore", vector(lensX, lensY, -2), vector(lensX, lensY, 1), lensRadius)]);

        namePart(context, front, "Front face - flat stock");
        namePart(context, rear, "Removable rear face - flat stock");
        namePart(context, integratedChassis, "Printed chassis with integrated finder");
        namePart(context, bezel, "Lens bezel");
    }, {
        "width" : 85 * millimeter, "height" : 52 * millimeter, "depth" : 25 * millimeter,
        "panel" : 3.175 * millimeter, "lens" : 7 * millimeter, "portDepth" : 13 * millimeter,
        "portWidth" : 9.5 * millimeter, "portHeight" : 3.8 * millimeter, "portOffset" : 0 * millimeter,
        "finderWidth" : 19 * millimeter, "finderHeight" : 8 * millimeter
    });
