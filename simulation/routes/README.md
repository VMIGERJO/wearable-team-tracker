# Routes in the format of the routes app

The routes app itself made these two files. Its router planned them over a made-up network of paths, and its export for watches wrote them. The places are invented and lie in the North Sea.

| File | Route |
| --- | --- |
| `loop.json` | The path of the simulated walker, once round. 2.4 km with 6 turns |
| `out_and_back.json` | The first part of that path to a point and back along the same path |

The network has a corner every 32 metres, so the route is up to 5 metres from the path that the walker follows. The app's own shortening adds at most 1 metre, which is the `err` in the files.
