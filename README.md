# vtf-libs

`vtf-libs` is a general-purpose helper library designed to streamline and accelerate Vulkan application development. 

---

## Key Features

Beyond standard Vulkan boilerplate reduction, the library provides comprehensive and robust support for modern Vulkan features, including:

* **Synchronization2** & **RenderPass 2**
* **Dynamic Rendering** & **Shader Objects**
* **Ray Tracing**
* **Descriptor Buffers** & **Descriptor Heaps**
* ...and various other features driven by the utilization of the above technologies.

---

## Usage & Examples

To see `vtf-libs` in action, you can use the separate [vulkan tests repository](https://github.com/michau-jakubek/vulkan.git) as a reference. 

> 💡 **Historical Note:** Up until version `1.5.0.1`, the library and the test suite were coupled together in a single repository. They have now been cleanly decoupled.

### Building with Examples

You can link and build the library alongside the example project by using the following CMake switches:

```bash
# Using a local path to the library
cmake -DVTF_LIBS_DIR=<path_to_vtf_libs> ..
```
```bash
# Or fetching it directly via Git URL
cmake -DVTF_LIBS_GIT_URL=https://github.com/michau-jakubek/vtf-libs.git ..
```

***

For detailed instructions on configuration flags and setup, please refer to the [README.md](https://github.com/michau-jakubek/vulkan/blob/main/README.md) file in the vulkan tests repository.

Feel the true power of Vulkan with vtf-libs — **Good luck!**
