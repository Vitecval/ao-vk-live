"""Blender background renderer/exporter for the actual 0.8.3 pilot meshes.

Run after tree-pilot-083.py. Original game assets are confined to build/.
This is an asset study, not a screenshot from the game client.
"""
import json
import math
import struct
from pathlib import Path
import sys

import bpy
from mathutils import Vector
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT/'artwork/trees-083'
OUTPUT = ROOT/'build/horizon-083/trees'
MODE = sys.argv[sys.argv.index('--')+1] if '--' in sys.argv else 'all'


def material(texture, cutout):
    name = texture.stem+('-cutout' if cutout else '')
    if name in bpy.data.materials:return bpy.data.materials[name]
    m=bpy.data.materials.new(name);m.use_nodes=True
    nodes=m.node_tree.nodes;nodes.clear();links=m.node_tree.links
    output=nodes.new('ShaderNodeOutputMaterial')
    image=nodes.new('ShaderNodeTexImage');image.image=bpy.data.images.load(str(texture),check_existing=True)
    image.interpolation='Linear';image.extension='EXTEND' if cutout else 'REPEAT'
    surface=nodes.new('ShaderNodeBsdfPrincipled')
    surface.inputs['Roughness'].default_value=.87
    links.new(image.outputs['Color'],surface.inputs['Base Color'])
    if cutout:
        surface.inputs['Subsurface Weight'].default_value=.035
        threshold=nodes.new('ShaderNodeMath');threshold.operation='GREATER_THAN';threshold.inputs[1].default_value=.5
        links.new(image.outputs['Alpha'],threshold.inputs[0])
        transparent=nodes.new('ShaderNodeBsdfTransparent');mix=nodes.new('ShaderNodeMixShader')
        links.new(threshold.outputs[0],mix.inputs[0]);links.new(transparent.outputs[0],mix.inputs[1]);links.new(surface.outputs[0],mix.inputs[2]);links.new(mix.outputs[0],output.inputs['Surface'])
    else:
        noise=nodes.new('ShaderNodeTexNoise');noise.inputs['Scale'].default_value=75
        bump=nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.11;bump.inputs['Distance'].default_value=.025
        links.new(noise.outputs['Fac'],bump.inputs['Height']);links.new(bump.outputs['Normal'],surface.inputs['Normal'])
        links.new(surface.outputs[0],output.inputs['Surface'])
    m.diffuse_color=(.45,.38,.22,1)
    m.use_backface_culling=False
    return m


def load_tree(folder, parts, name, x=0):
    objects=[]
    for part in parts:
        with np.load(folder/part['file']) as p:
            # AO Y up / left handed -> Blender Z up / right handed.
            positions=p['positions'][:,[0,2,1]].copy();positions[:,1]*=-1
            faces=p['indices'].reshape(-1,3)[:,[0,2,1]]
            uv=p['uv'].copy();uv[:,1]=1-uv[:,1]
            mesh=bpy.data.meshes.new(name+' geometry');mesh.from_pydata(positions.tolist(),[],faces.tolist());mesh.update()
            layer=mesh.uv_layers.new(name='UVMap')
            for polygon in mesh.polygons:
                for loop in polygon.loop_indices:layer.data[loop].uv=uv[mesh.loops[loop].vertex_index]
                polygon.use_smooth=not bool(p['cutout'])
            mesh.materials.append(material(Path(str(p['texture'])),bool(p['cutout'])))
            obj=bpy.data.objects.new(name+(' foliage' if p['cutout'] else ' wood'),mesh)
            bpy.context.collection.objects.link(obj);obj.location.x=x
            objects.append(obj)
    return objects


def aim(obj, point):obj.rotation_euler=(Vector(point)-obj.location).to_track_quat('-Z','Y').to_euler()


def finish_gltf(path):
    # Blender's transparent/opaque mix exports the right textures but omits
    # glTF's cutout mode. Declare it explicitly so other viewers keep leaf holes.
    data=path.read_bytes();size,kind=struct.unpack_from('<II',data,12)
    document=json.loads(data[20:20+size])
    for m in document['materials']:
        if 'cutout' in m.get('name',''):
            m.update(alphaMode='MASK',alphaCutoff=.5,doubleSided=True)
    encoded=json.dumps(document,separators=(',',':')).encode();encoded+=b' '*((-len(encoded))%4)
    tail=data[20+size:]
    path.write_bytes(struct.pack('<4sII',b'glTF',2,20+len(encoded)+len(tail))+struct.pack('<II',len(encoded),kind)+encoded+tail)


def studio():
    bpy.ops.object.select_all(action='SELECT');bpy.ops.object.delete(use_global=False)
    scene=bpy.context.scene
    scene.render.engine='CYCLES';scene.cycles.samples=32;scene.cycles.use_denoising=True
    try:
        preferences=bpy.context.preferences.addons['cycles'].preferences
        preferences.compute_device_type='OPTIX';preferences.get_devices()
        for device in preferences.devices:device.use=device.type!='CPU'
        if any(d.use for d in preferences.devices):scene.cycles.device='GPU'
    except Exception:pass
    scene.render.resolution_percentage=100;scene.render.image_settings.file_format='PNG'
    scene.render.film_transparent=False;scene.world.use_nodes=True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.32,.42,.55,1)
    scene.world.node_tree.nodes['Background'].inputs[1].default_value=.55
    scene.view_settings.view_transform='AgX'
    bpy.ops.object.light_add(type='SUN',location=(-12,-15,25));sun=bpy.context.object
    sun.data.energy=2.8;sun.data.angle=.12;aim(sun,(0,0,0))
    bpy.ops.object.light_add(type='AREA',location=(12,-6,16));fill=bpy.context.object
    fill.data.energy=1800;fill.data.shape='DISK';fill.data.size=20;aim(fill,(0,0,8))
    bpy.ops.mesh.primitive_plane_add(size=2000,location=(0,0,-.08))
    floor=bpy.context.object;floor.name='Preview ground (not AO terrain)'
    m=bpy.data.materials.new('matte preview ground');m.diffuse_color=(.085,.11,.085,1);m.use_nodes=True
    principled=m.node_tree.nodes.get('Principled BSDF');principled.inputs['Base Color'].default_value=(.085,.11,.085,1);principled.inputs['Roughness'].default_value=.98
    floor.data.materials.append(m)
    bpy.ops.object.camera_add();camera=bpy.context.object;camera.data.type='ORTHO';camera.data.lens=50;scene.camera=camera
    return scene,camera


def render(scene,camera,filename,location,target,scale,width=1800,height=1100):
    camera.location=location;aim(camera,target);camera.data.ortho_scale=scale
    scene.render.resolution_x=width;scene.render.resolution_y=height
    scene.render.filepath=str(OUTPUT/filename)
    bpy.ops.render.render(write_still=True)


def main():
    manifest=json.loads((ASSETS/'manifest.json').read_text())
    original=json.loads((OUTPUT/'originals/21025.json').read_text())
    scene,camera=studio()
    original_objects=load_tree(OUTPUT/'originals',original['parts'],'Original oak')
    lod_objects=[load_tree(ASSETS,lod['parts'],f'Oak LOD {lod["level"]}') for lod in manifest['lods']]
    all_trees=original_objects+sum(lod_objects,[])
    lo,hi=np.array(manifest['original_bounds']);height=float(hi[1]-lo[1]);width=float(hi[0]-lo[0])
    centerx=float((lo[0]+hi[0])*.5);centerz=float((lo[2]+hi[2])*.5)
    for obj in all_trees:obj.location=(-centerx,centerz,-lo[1]);obj.hide_render=True
    # Export source meshes with two materials, packed textures and all three LODs.
    bpy.ops.object.select_all(action='DESELECT')
    for level,objects in enumerate(lod_objects):
        for obj in objects:obj.hide_render=False;obj.select_set(True)
        bpy.context.view_layer.objects.active=objects[0]
        bpy.ops.export_scene.gltf(filepath=str(ASSETS/f'oak-lod{level}.glb'),export_format='GLB',use_selection=True,export_materials='EXPORT',export_yup=True)
        finish_gltf(ASSETS/f'oak-lod{level}.glb')
        for obj in objects:obj.select_set(False);obj.hide_render=True
    if MODE!='exports':
        spacing=width*.68+1
        for obj in original_objects:obj.hide_render=False;obj.location.x-=spacing
        for obj in lod_objects[0]:obj.hide_render=False;obj.location.x+=spacing
        render(scene,camera,'oak-comparison.png',(height*.4,-height*2.2,height*.78),(0,0,height*.47),max(height*1.9,width*2.9))
        # Same original/pilot bases at a closer spacing, seen from above the soil.
        for obj in original_objects:obj.location.x+=spacing-5
        for obj in lod_objects[0]:obj.location.x-=spacing-5
        render(scene,camera,'oak-root-comparison.png',(4,-17,9),(0,0,1.0),18,1800,1100)
        for obj in original_objects:obj.location.x-=spacing-5
        for obj in lod_objects[0]:obj.location.x+=spacing-5
        for obj in original_objects:obj.hide_render=True;obj.location.x+=spacing
        for obj in lod_objects[0]:obj.location.x-=spacing
        render(scene,camera,'oak-detail.png',(height*.43,-height*1.9,height*.8),(0,0,height*.48),height*1.14,1300,1500)
        render(scene,camera,'oak-reverse.png',(-height*1.6,height*.9,height*.8),(0,0,height*.48),height*1.14,1300,1500)
        for obj in lod_objects[0]:obj.hide_render=True
        for level,objects in enumerate(lod_objects):
            for obj in objects:obj.hide_render=False;obj.location.x+=(level-1)*width*1.3
        render(scene,camera,'oak-detail-levels.png',(height*.35,-height*3,height*.85),(0,0,height*.46),max(height*2.5,width*4.2),2100,1100)
        for level,objects in enumerate(lod_objects):
            for obj in objects:obj.hide_render=level!=0;obj.location.x-=(level-1)*width*1.3
    # A ready-to-open source scene, with the pilot visible and original hidden.
    for obj in original_objects:obj.hide_set(True);obj.hide_render=True
    for level,objects in enumerate(lod_objects):
        for obj in objects:obj.hide_set(level!=0);obj.hide_render=level!=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS/'oak-pilot.blend'))
    print('TREE_PILOT_RENDER_COMPLETE')


if __name__=='__main__':main()
